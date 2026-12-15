"""传送用户整个原始gamedata；逐文件读回SHA256核验，可按本地记录继续。"""
import argparse
import ftplib
import hashlib
import json
import os
from pathlib import Path
import time


class RetryFTP(ftplib.FTP):
    def makepasv(self):
        for attempt in range(5):
            try:return super().makepasv()
            except ftplib.error_temp as error:
                if not str(error).startswith('451') or attempt == 4:raise
                time.sleep(1)


def digest(path):
    h=hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda:stream.read(1024*1024),b''):h.update(block)
    return h.hexdigest()


def transfer_files(source, sound_archive=None, loose_sound=False):
    source = source.resolve(strict=True)
    if loose_sound and not any(entry.name.casefold() == 'palsound' and entry.is_dir()
                               for entry in source.iterdir()):
        raise ValueError('兼容模式需要原 PALSound 目录')
    if sound_archive is not None:
        if sound_archive.is_symlink() or not sound_archive.is_file():
            raise ValueError('PALSound.cpk 必须是现有的普通文件')
        sound_archive = sound_archive.resolve(strict=True)
    elif not loose_sound:
        sound_archive = next((entry for entry in source.iterdir()
                              if entry.name.casefold() == 'palsound.cpk' and
                              entry.is_file() and not entry.is_symlink()), None)

    files = {}
    for directory, folders, names in os.walk(source):
        base = Path(directory)
        if base == source and (sound_archive is not None or loose_sound):
            if sound_archive is not None:
                folders[:] = [name for name in folders if name.casefold() != 'palsound']
            names = [name for name in names if name.casefold() != 'palsound.cpk']
        for name in names:
            path = base / name
            if path.is_symlink() or not path.resolve().is_relative_to(source):
                raise ValueError('原目录含目录外链接')
            if path.is_file():
                files[path.relative_to(source).as_posix()] = path
    if sound_archive is not None:
        files['PALSound.cpk'] = sound_archive
    return files


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host',required=True)
    parser.add_argument('--port',type=int,default=5000)
    parser.add_argument('--user',required=True)
    parser.add_argument('--source',type=Path,required=True)
    parser.add_argument('--destination',default='/switch/pal4-test/PAL4/gamedata')
    parser.add_argument('--record-root',type=Path,required=True)
    sound=parser.add_mutually_exclusive_group()
    sound.add_argument('--sound-archive',type=Path,help='使用本机 PALSound.cpk，跳过源 PALSound 目录')
    sound.add_argument('--loose-sound',action='store_true',help='旧版兼容，传送松散 PALSound 文件')
    args=parser.parse_args()
    password=os.environ.get('PAL4_SWITCH_FTP_PASSWORD')
    if not password:parser.error('密码必须通过PAL4_SWITCH_FTP_PASSWORD提供')
    source=args.source.resolve(strict=True)
    if source.name.lower()!='gamedata':parser.error('source必须是用户指定的原gamedata目录')
    destination=args.destination.rstrip('/')
    if not destination.startswith('/switch/pal4-test/') or '..' in destination.split('/'):parser.error('目标必须位于独立pal4-test目录')
    args.record_root.mkdir(parents=True,exist_ok=True)
    progress_path=args.record_root/'progress.json';journal_path=args.record_root/'verified.jsonl'
    paths=transfer_files(source,args.sound_archive,args.loose_sound)
    files=sorted(paths.items(),key=lambda pair:(pair[1].name.lower()!='wj025.wav',pair[1].stat().st_size,pair[0]))
    entries=[]
    for member,path in files:entries.append(dict(member=member,bytes=path.stat().st_size,sha256=digest(path)))
    manifest=dict(source=str(source),destination=destination,contains_user_assets=True,files=entries,
                  sound_mode='archive' if 'PALSound.cpk' in paths else 'loose',total_bytes=sum(e['bytes'] for e in entries))
    if 'PALSound.cpk' in paths:
        manifest['sound_archive_source']=str(paths['PALSound.cpk'])
    (args.record_root/'source-manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2),encoding='utf-8')
    verified={}
    if journal_path.exists():
        for line in journal_path.read_text(encoding='utf-8').splitlines():
            try:item=json.loads(line)
            except json.JSONDecodeError:continue
            verified[item['member']]=item
    state=dict(host=args.host,destination=destination,total_files=len(entries),total_bytes=manifest['total_bytes'],verified_files=0,verified_bytes=0,complete=False,status='running',current_member='',current_phase='manifest_ready',current_bytes=0)
    started=time.monotonic();last_progress=0.;ftp=None;directories=set()
    def progress(force=False):
        nonlocal last_progress
        now=time.monotonic()
        if not force and now-last_progress<5:return
        last_progress=now;state['elapsed_seconds']=round(now-started,1)
        temporary=progress_path.with_suffix('.tmp');temporary.write_text(json.dumps(state,ensure_ascii=False,indent=2),encoding='utf-8');os.replace(temporary,progress_path)
    def connect():
        nonlocal ftp,directories
        if ftp:
            try:ftp.close()
            except OSError:pass
        ftp=RetryFTP();ftp.connect(args.host,args.port,timeout=25);ftp.login(args.user,password);ftp.voidcmd('TYPE I');directories=set()
    def size(remote):
        try:return ftp.size(remote)
        except ftplib.error_perm as error:
            if str(error).startswith('550'):return None
            raise
    def mkdirs(remote):
        current=''
        for part in remote.split('/'):
            if not part:continue
            current+='/'+part
            if current in directories:continue
            try:ftp.mkd(current)
            except ftplib.error_perm as error:
                if not str(error).startswith(('550','521')):raise
            directories.add(current)
    def remote_hash(remote):
        h=hashlib.sha256();state['current_phase']='readback';state['current_bytes']=0;progress(True)
        def receive(block):h.update(block);state['current_bytes']+=len(block);progress()
        ftp.retrbinary('RETR '+remote,receive,blocksize=1024*1024)
        return h.hexdigest()
    print(f"原资源清单：{len(entries)}文件，{manifest['total_bytes']/1024**3:.3f} GiB",flush=True)
    progress(True)
    try:
        with journal_path.open('a',encoding='utf-8',buffering=1) as journal:
            for entry in entries:
                member=entry['member'];remote=destination+'/'+member;path=paths[member]
                state.update(current_member=member,current_phase='checking',current_bytes=0);progress(True)
                for attempt in range(6):
                    try:
                        if ftp is None:connect()
                        previous=verified.get(member)
                        installed=size(remote)
                        if previous and previous['sha256']==entry['sha256'] and previous['bytes']==entry['bytes'] and installed==entry['bytes']:
                            action='resumed_verified';break
                        if installed==entry['bytes'] and remote_hash(remote)==entry['sha256']:
                            action='already_equal';break
                        mkdirs(remote.rsplit('/',1)[0]);temporary=remote+'.upload';backup=remote+'.previous'
                        state.update(current_phase='uploading',current_bytes=0);progress(True)
                        # 中断后仅重传当前文件，绝不对未知前缀盲目REST续写。
                        def sent(block):state['current_bytes']+=len(block);progress()
                        with path.open('rb') as stream:ftp.storbinary('STOR '+temporary,stream,blocksize=1024*1024,callback=sent)
                        if size(temporary)!=entry['bytes'] or remote_hash(temporary)!=entry['sha256']:raise RuntimeError('上传读回SHA256不符：'+member)
                        if size(backup) is not None:ftp.delete(backup)
                        had_previous=installed is not None
                        if had_previous:ftp.rename(remote,backup)
                        try:ftp.rename(temporary,remote)
                        except Exception:
                            if had_previous:ftp.rename(backup,remote)
                            raise
                        if size(remote)!=entry['bytes']:raise RuntimeError('提交尺寸不符：'+member)
                        if had_previous:ftp.delete(backup)
                        action='copied';break
                    except (OSError,ftplib.Error,RuntimeError) as error:
                        state['last_error']=str(error);state['current_phase']='retrying';progress(True)
                        if ftp:
                            try:ftp.close()
                            except OSError:pass
                        ftp=None
                        if attempt==5:raise
                        print(f"重试{attempt+1}/5：{member}：{error}",flush=True);time.sleep(min(attempt+1,5))
                item=dict(**entry,action=action);journal.write(json.dumps(item,ensure_ascii=False)+'\n');verified[member]=item
                state['verified_files']+=1;state['verified_bytes']+=entry['bytes'];state.pop('last_error',None);progress(True)
                if state['verified_files']%100==0 or member.lower() in ('palsound/wj025.wav','palsound.cpk') or entry['bytes']>16*1024*1024:
                    print(f"已核验 {state['verified_files']}/{len(entries)}，{state['verified_bytes']/1024**3:.3f} GiB：{member}",flush=True)
        state.update(complete=True,status='complete',current_phase='complete');progress(True);print('全部原资源传输和SHA256读回核验完成',flush=True)
    except Exception:
        state['status']='failed';progress(True);raise
    finally:
        if ftp:ftp.close()


if __name__=='__main__':main()
