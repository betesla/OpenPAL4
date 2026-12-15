"""Update verified environment caches; publish arena.p4d only after all meshes."""
import argparse
import ftplib
import time
import hashlib
import io
import json
import os
from pathlib import Path
import runpy
RetryFTP=runpy.run_path(str(Path(__file__).with_name('deploy-ftp.py')))['RetryFTP']

def deploy(root,proof,host,port,user,record):
    manifest_path=root/'manifest.json'
    manifest=json.loads(manifest_path.read_text(encoding='utf8'))
    verified=json.loads(proof.read_text(encoding='utf-8-sig'))
    if not verified['passed'] or verified['manifest_sha256']!=hashlib.sha256(manifest_path.read_bytes()).hexdigest():
        raise ValueError('Environment manifest lacks matching original-package verification')
    files=[e for e in manifest['cache_members'] if e['member'].startswith('environment/')]+[next(e for e in manifest['cache_members'] if e['member']=='arena.p4d')]
    for e in files:
        name=Path(e['member'])
        if name.is_absolute() or '..' in name.parts or name.suffix not in ('.p4s','.p4d'):
            raise ValueError('Invalid environment cache member')
        data=(root/name).read_bytes()
        if len(data)!=e['bytes'] or hashlib.sha256(data).hexdigest()!=e['sha256']:
            raise ValueError('Local cache does not match verified manifest')
    password=os.environ['PAL4_SWITCH_FTP_PASSWORD']
    for component in (manifest['world'],manifest['scene']):
        if not component or len(component)>64 or any(not (c.isascii() and (c.isalnum() or c in '_-')) for c in component):
            raise ValueError('Invalid arena identity')
    target=f"/switch/pal4-test/PAL4/cache/arena/{manifest['world']}/{manifest['scene']}"
    results=[]
    for e in files:
        for attempt in range(5):
            try:
                with RetryFTP() as ftp:
                    ftp.connect(host,port,timeout=20);ftp.login(user,password);ftp.voidcmd('TYPE I')
                    remote=target+'/'+e['member'];parent=remote.rsplit('/',1)[0]
                    try:ftp.mkd(parent)
                    except ftplib.error_perm:ftp.cwd(parent)
                    def size(name):
                        try:return ftp.size(name)
                        except ftplib.error_perm as error:
                            if str(error).startswith('550'):return None
                            raise
                    installed=size(remote)
                    equal=False
                    if installed==e['bytes']:
                        check=hashlib.sha256();ftp.retrbinary('RETR '+remote,check.update,blocksize=65536)
                        equal=check.hexdigest()==e['sha256']
                    if not equal:
                        data=(root/e['member']).read_bytes();temporary=remote+'.upload'
                        ftp.storbinary('STOR '+temporary,io.BytesIO(data),blocksize=65536)
                        check=hashlib.sha256();ftp.retrbinary('RETR '+temporary,check.update,blocksize=65536)
                        if check.hexdigest()!=e['sha256']:raise RuntimeError('FTP cache readback mismatch')
                        if installed is not None:
                            backup=remote+'.before-environment-028'
                            if size(backup) is not None:raise RuntimeError('Backup already exists; refusing to overwrite')
                            ftp.rename(remote,backup)
                        try:ftp.rename(temporary,remote)
                        except Exception:
                            if installed is not None:ftp.rename(backup,remote)
                            raise
                    results.append(e)
                    record.parent.mkdir(parents=True,exist_ok=True)
                    record.write_text(json.dumps({'host':host,'destination':target,'files':results,'complete':len(results)==len(files)},indent=2),encoding='utf8')
                    print('verified',e['member'],flush=True)
                    break
            except (ftplib.error_temp,OSError,EOFError):
                if attempt==4:raise
                time.sleep(2)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('root',type=Path);p.add_argument('proof',type=Path);p.add_argument('record',type=Path)
    p.add_argument('--host',required=True);p.add_argument('--port',type=int,default=5000);p.add_argument('--user',required=True)
    a=p.parse_args();deploy(a.root,a.proof,a.host,a.port,a.user,a.record)
