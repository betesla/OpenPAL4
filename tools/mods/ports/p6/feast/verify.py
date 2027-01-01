"""Signed host check; uses no graphics, installed game or player saves."""
from pathlib import Path
import argparse,json,subprocess

def require(ok,detail):
    if not ok: raise ValueError(detail)

def verify(host,root):
    owner='local.feast'
    lib,trust,profile=root/'library',root/'trust.json',root/'profile.json'
    plan=subprocess.run([host,'plan',lib,trust,profile],stdout=subprocess.PIPE)
    receipt=json.loads(plan.stdout)
    require(plan.returncode==0 and receipt['ok'],str(receipt)[:1000])
    data=receipt['data']
    lock=data['lock']
    res={k for k,v in lock['resources'].items() if v==owner}
    require({'scene/banquet','ui/panels/feast','economy/venue/'+owner}<=res,'venue')
    streams={k for k in res if k.startswith('stream/scene-assets/'+owner+'/')}
    require(sum(k.endswith('/model.dff') for k in streams)==160,'cast')
    require(sum('/clips/dance' in k for k in streams)==800,'motion')
    require(sum(k.startswith('stream/scene-audio/'+owner+'/') for k in res)==5,'audio')
    require(not any(k.startswith('actors/') for k in res),'global replacement')
    with subprocess.Popen([host,'session',lib,trust],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
        def send(op,**payload):
            proc.stdin.write(json.dumps(dict(op=op,**payload)).encode()+b'\n')
            proc.stdin.flush()
            result=json.loads(proc.stdout.readline())
            require(result['ok'],str(result)[:1000])
            return result['data']
        try:
            require(json.loads(proc.stdout.readline())['data']['protocol']==1,'protocol')
            send('activate',request='venue',lock=lock,profile=json.loads(profile.read_bytes()))
            for i in range(-1,17):
                response=send('ui.action',owner=owner,handler='press',value=i)
                require(response['result']==(i if 0<=i<15 else -1),response)
            require(send('ui.action',owner=owner,handler='leave',value=15)['result']==15,'exit')
            send('activate',request='disable',profile=dict(base='pal4.base',enabled=[]))
        finally:
            proc.stdin.close()
    require(proc.returncode==0,'host failed')
    (root/'lock.json').write_text(json.dumps(lock,ensure_ascii=False),'utf8')
    print('PASS plan, activate, signed actions, deactivate:',data['lockSha256'])

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host',type=Path,required=True)
    parser.add_argument('--root',type=Path,default=Path('I:/PAL4/objs/mod-s4/p6/feast'))
    args=parser.parse_args()
    verify(args.host,args.root)
