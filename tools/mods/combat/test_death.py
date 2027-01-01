"""Death decisions: offline package contract, TS vectors, or a signed host session."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

HERE=Path(__file__).resolve().parent
BASE=HERE/'pal4.base'
DEMO=HERE/'demo.death'
API='pal4.rules.death'
METHOD='deathDecision'

def vectors(challenge):
    for requested in (0,1,2,3,4):
        for marker in (-1,0,1,2):
            for health in (0,1,2,3,4):
                for player in (0,1):
                    x=dict(requested=requested,reviveState=marker,healthState=health,player=player)
                    armed=requested==3 and marker==1 and (not challenge or player==1)
                    want=dict(revive=int(armed),hpBasis=(5000 if challenge else 10000) if armed else 0,
                              consumeSkill=7432 if armed else 0)
                    yield METHOD,x,want

def verify():
    base=json.loads((BASE/'mod.json').read_bytes())
    demo=json.loads((DEMO/'mod.json').read_bytes())
    spec=base['provides'][API]['structured'][METHOD]
    sig=json.dumps([spec['input'],spec['output']],sort_keys=True,separators=(',',':'))
    target='@service/'+API+'::'+METHOD+'(json)->json'
    fingerprint=hashlib.sha256(('pal4.service.json.v1:'+target+':'+sig).encode()).hexdigest()
    assert base['version']=='1.9.0' and 'src/death.ts' in base['scriptParts']
    assert demo['hooks']==[dict(target=target,phase='replace',fingerprint=fingerprint,handler='lastStand')]
    assert demo['requires']==dict(interfaces={API:'^1.0.0'},capabilities=['vk.save.branch@1'])
    for challenge in (False,True):
        for _,x,y in vectors(challenge):
            assert x.keys()==spec['input'].keys() and y.keys()==spec['output'].keys()
    print('PASS contract, 400 reference vectors shaped; no VM executed yet')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('host',nargs='?',type=Path)
    p.add_argument('official',nargs='?',type=Path)
    p.add_argument('--offline',action='store_true',help='Execute actual TS via Node, no signatures')
    p.add_argument('--schema',action='store_true',help='Only Python static checks')
    args=p.parse_args()
    verify()
    if args.schema:return
    sample=(DEMO/'src/main.ts').read_text('utf8')
    if args.offline:
        if args.host or args.official:p.error('offline excludes host options')
        calls=[];expected=[]
        for alt,name in [(False,METHOD),(True,'lastStand')]:
            for _,x,y in vectors(alt):
                calls.append(name+'('+json.dumps(x)+')')
                expected.append(y)
        body=(BASE/'src/death.ts').read_text('utf8')+'\n'+sample+'\nconsole.log(JSON.stringify(['+','.join(calls)+']))'
        got=json.loads(subprocess.check_output(['node','--input-type=commonjs-typescript'],input=body.encode(),timeout=20))
        for call,result,want in zip(calls,got,expected,strict=True):
            if result!=want:raise ValueError((call,result,want))
        print('PASS TS vectors:',len(expected),'(no signed or player run)')
        return
    if not args.host or not args.official:p.error('specify host and official or --offline')
    from signed_rule_case import exercise
    alternate=sample[sample.index('function lastStand('):].replace('function lastStand(','function alternate(')
    with TemporaryDirectory() as tmp:
        exercise(args.host.resolve(),args.official.resolve(),Path(tmp),None,api=API,
                 extension='test.death',method=METHOD,alternate=alternate,vectors=vectors,
                 provider_source=alternate.replace('function alternate(','function deathDecision('))

if __name__=='__main__':main()
