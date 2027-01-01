"""Author a detached-signed HTTPS block index from a native verified package."""
import argparse,json,subprocess
from pathlib import Path
from urllib.parse import urlsplit

def request(host,op,archive,trust):
    reply=json.loads(subprocess.check_output([str(host),op,str(archive),str(trust)]))
    if not reply.get('ok'):raise ValueError(reply.get('error'))
    return reply['data']
def main():
    p=argparse.ArgumentParser()
    for x in ('host','archive','trust','key','out'):p.add_argument('--'+x,type=Path,required=True)
    p.add_argument('--base-url',required=True);a=p.parse_args();url=urlsplit(a.base_url)
    if url.scheme!='https' or not url.netloc or url.username or url.password or url.query or url.fragment:raise ValueError('Expected credential-free HTTPS directory URL')
    archive=a.archive.resolve(strict=True);manifest=request(a.host,'inspect',archive,a.trust);blocks=request(a.host,'stream-plan',archive,a.trust)
    value={'format':1,'package':manifest['id'],'digest':manifest['digest'],'blocks':{k:{'size':v,'url':a.base_url.rstrip('/')+'/'+k} for k,v in sorted(blocks.items())}}
    raw=(json.dumps(value,sort_keys=True,separators=(',',':'))+'\n').encode();sig=subprocess.check_output(['node',str(Path(__file__).parents[1]/'sign.cjs'),'sign',str(a.key)],input=raw)
    out=a.out;signature=Path(str(out)+'.sig')
    if out.exists() or signature.exists():raise FileExistsError('Use new output names')
    with out.open('xb') as f:f.write(raw)
    try:
        with signature.open('xb') as f:f.write(sig)
    except BaseException:
        out.unlink();raise
    print('Signed block index:',out,'blocks:',len(blocks))
if __name__=='__main__':main()
