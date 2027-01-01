"""Byte-for-byte proof of every actor resource and native locked replay."""
import argparse, collections, hashlib, json, struct, subprocess, zipfile, zlib
from pathlib import Path

def main():
    p=argparse.ArgumentParser();p.add_argument('--source',type=Path,required=True);p.add_argument('--root',type=Path,required=True);p.add_argument('--host',type=Path,required=True);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    if a.report.exists():raise FileExistsError('report already exists')
    archive=a.root/'library/local.lm107_compact.p4mod';data=archive.read_bytes()
    if data[:8]!=b'P4MOD1\r\n':raise ValueError('archive format')
    count=struct.unpack_from('<I',data,8)[0];offset=12;files={}
    for _ in range(count):
        n,size=struct.unpack_from('<II',data,offset);offset+=8;name=data[offset:offset+n].decode('ascii');offset+=n
        if name in files or offset+size>len(data)-64:raise ValueError('duplicate or truncated')
        files[name]=data[offset:offset+size];offset+=size
    if offset!=len(data)-64:raise ValueError('invalid archive tail')
    manifest=json.loads(files['mod.json']);mapping=manifest['resources'];counts=collections.Counter()
    with zipfile.ZipFile(a.source) as source:
        expected={('actors/'+x.filename.lower().removeprefix('gamedata/')):x for x in source.infolist() if x.filename.lower().startswith('gamedata/palactor/')}
        if set(mapping)!=set(expected):raise ValueError('source resource keys differ')
        for key,item in expected.items():
            raw=source.read(item);packed=files[mapping[key]]
            if packed[:4]!=b'P4Z1' or struct.unpack_from('<I',packed,4)[0]!=len(raw) or zlib.decompress(packed[8:])!=raw:raise ValueError('content mismatch '+key)
            counts[key.split('/')[2]]+=1
    result=subprocess.run([str(a.host),'replay',str(a.root/'library'),str(a.root/'trust.json'),str(a.root/'profile.json'),str(a.root/'profile.lock')],capture_output=True,text=True,encoding='utf8',check=True)
    reply=json.loads(result.stdout)
    if not reply.get('ok'):raise ValueError('replay rejected')
    report={'sourceSha256':hashlib.file_digest(a.source.open('rb'),'sha256').hexdigest(),'packageSha256':hashlib.sha256(data).hexdigest(),'resources':len(mapping),'models':dict(counts),'allSourceBytesEqual':True,'replay':reply}
    a.report.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf8');print(json.dumps({k:v for k,v in report.items() if k!='replay'},ensure_ascii=False))
if __name__=='__main__':main()
