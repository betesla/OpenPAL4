"""只读核对用户原gamedata与SD卡副本：清单、大小及逐文件SHA256。"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import time


def sha256(path):
    digest=hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda:stream.read(1024*1024),b''):digest.update(block)
    return digest.hexdigest().upper()


def inventory(root):
    result={};pending=[root]
    while pending:
        directory=pending.pop()
        with os.scandir(directory) as items:
            for entry in items:
                if entry.is_symlink() or (hasattr(entry,'is_junction') and entry.is_junction()):raise RuntimeError('不核对目录链接：'+entry.path)
                if entry.is_dir(follow_symlinks=False):pending.append(Path(entry.path));continue
                if not entry.is_file(follow_symlinks=False):continue
                path=Path(entry.path);member=path.relative_to(root).as_posix();key=member.casefold()
                if key in result:raise RuntimeError('文件名忽略大小写后冲突：'+member)
                result[key]=(member,path,entry.stat(follow_symlinks=False).st_size)
                if len(result)%10000==0:print(f'正在枚举 {root}：{len(result)} 文件',flush=True)
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source',type=Path,required=True)
    parser.add_argument('--target',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--override',action='append',default=[],help='目标相对路径=源相对路径，例如ui.cpk=ui.cpk.original')
    args=parser.parse_args();source=args.source.resolve(strict=True);target=args.target.resolve(strict=True)
    if not source.is_dir() or not target.is_dir() or source==target:parser.error('需要两个不同的实际目录')
    args.output.mkdir(parents=True,exist_ok=True)
    expected=inventory(source);actual=inventory(target)
    overrides={}
    for item in args.override:
        destination,reference=item.split('=',1)
        if '..' in Path(destination).parts or '..' in Path(reference).parts or Path(destination).is_absolute() or Path(reference).is_absolute():parser.error('override必须是目录内相对路径')
        key=reference.replace('\\','/').casefold()
        if key not in expected:raise RuntimeError('源替代文件不存在：'+reference)
        _,path,size=expected[key]
        expected.pop(key)
        member=destination.replace('\\','/');expected[member.casefold()]=(member,path,size);overrides[member]=str(path)

    state=dict(source=str(source),target=str(target),source_overrides=overrides,total_files=len(expected),source_bytes=sum(x[2] for x in expected.values()),target_files=len(actual),target_bytes=sum(x[2] for x in actual.values()),checked_files=0,checked_bytes=0,matched_files=0,missing=[],different=[],read_errors=[],extras=[],complete=False,status='running')
    started=time.monotonic();last=0
    def progress(force=False):
        nonlocal last
        now=time.monotonic()
        if not force and now-last<5:return
        last=now;state['elapsed_seconds']=round(now-started,1)
        temporary=args.output/'progress.tmp';temporary.write_text(json.dumps(state,ensure_ascii=False,indent=2),encoding='utf-8');temporary.replace(args.output/'progress.json')
    print(f"源{len(expected)}文件，卡内{len(actual)}文件；开始逐文件SHA256核对",flush=True);progress(True)
    with ThreadPoolExecutor(max_workers=2) as pool,(args.output/'files.jsonl').open('w',encoding='utf-8') as journal:
        for key,(member,path,size) in sorted(expected.items()):
            state['current_member']=member
            if key not in actual:
                state['missing'].append(dict(member=member,bytes=size));state['checked_files']+=1;progress();continue
            destination=actual[key][1];destination_size=actual[key][2]
            try:
                before=(path.stat().st_size,path.stat().st_mtime_ns,destination.stat().st_size,destination.stat().st_mtime_ns)
                local=pool.submit(sha256,path);remote=pool.submit(sha256,destination)
                expected_hash=local.result();actual_hash=remote.result()
                after=(path.stat().st_size,path.stat().st_mtime_ns,destination.stat().st_size,destination.stat().st_mtime_ns)
                if before!=after:raise RuntimeError('核对过程中源文件或目标文件发生变化')
                item=dict(member=member,source_bytes=size,target_bytes=destination_size,source_sha256=expected_hash,target_sha256=actual_hash,matched=size==destination_size and expected_hash==actual_hash)
                if item['matched']:state['matched_files']+=1
                else:state['different'].append(item)
                journal.write(json.dumps(item,ensure_ascii=False)+'\n');journal.flush();state['checked_bytes']+=destination_size
            except (OSError,RuntimeError) as error:state['read_errors'].append(dict(member=member,error=str(error)))
            state['checked_files']+=1;progress()
            if state['checked_files']%500==0 or size>128*1024*1024:print(f"已核对{state['checked_files']}/{len(expected)}，匹配{state['matched_files']}，缺失{len(state['missing'])}，不同{len(state['different'])}",flush=True)
        for key,(member,path,size) in sorted(actual.items()):
            if key not in expected:
                try:state['extras'].append(dict(member=member,bytes=size,sha256=sha256(path)))
                except OSError as error:state['read_errors'].append(dict(member=member,error=str(error)))
    state.update(complete=True,status='complete',passed=state['matched_files']==len(expected) and not state['read_errors'])
    state.pop('current_member',None);progress(True)
    (args.output/'verification.json').write_text(json.dumps(state,ensure_ascii=False,indent=2),encoding='utf-8')
    lines=['# Switch原资源核验','',f"核对范围：`{target}`",f"原始参照：`{source}`",'',f"原始文件 {len(expected)} 个；卡内 {len(actual)} 个；SHA256一致 {state['matched_files']} 个。",f"缺失 {len(state['missing'])} 个；内容/大小不同 {len(state['different'])} 个；读取错误 {len(state['read_errors'])} 个；额外文件 {len(state['extras'])} 个。",'','详细清单见 verification.json，逐文件哈希见 files.jsonl。']
    for title,key in [('缺失','missing'),('不同','different'),('读取错误','read_errors'),('额外','extras')]:
        if state[key]:lines+=['',title+'：','']+['- '+x['member'] for x in state[key]]
    (args.output/'核验结果.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
    print(json.dumps({k:state[k] for k in ['passed','total_files','target_files','matched_files','elapsed_seconds']},ensure_ascii=False),flush=True)
    print(f"缺失{len(state['missing'])}，不同{len(state['different'])}，读取错误{len(state['read_errors'])}，额外{len(state['extras'])}",flush=True)


if __name__=='__main__':main()
