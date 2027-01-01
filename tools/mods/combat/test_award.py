"""Award rules: source vectors or signed host replacement/branch/restore tests."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

HERE=Path(__file__).resolve().parent
BASE=HERE/'pal4.base'
API='pal4.rules.award'
ALTERNATES={
    'awardCount':('function alternate(x:any):{count:number} { return {count:x.origin===1?0:3}; }',
                  'return {count:1};','return {count:x.origin===1?0:3};'),
    'awardEligibility':('function alternate(x:any):{allowed:number} { return {allowed:x.level<99 && x.ready?1:0}; }',
                        '!x.defeated && x.level<99','x.level<99 && x.ready')
}

def vectors(method):
    def generate(modified):
        for origin in (0,1):
            for roll in (0,1,999):
                for item in (3175,0xffffffff):
                    for index in range(6 if origin else 4):
                        x=dict(origin=origin,roll=roll,item=item,slot=-1 if origin else index,
                               pool=index+1 if origin else 0,state=0 if origin else 3+index%2)
                        yield 'awardCount',x,dict(count=(0 if origin else 3) if modified and method=='awardCount' else 1)
        for level in (1,98,99):
            for bits in range(16):
                x=dict(slot=bits%4,level=level,amount=30,ready=bits&1,inactive=(bits>>1)&1,
                       focus=(bits>>2)&1,defeated=(bits>>3)&1)
                receives=x['ready'] if modified and method=='awardEligibility' else not x['defeated']
                yield 'awardEligibility',x,dict(allowed=int(level<99 and receives))
    return generate

def offline(source):
    config=json.loads((BASE/'mod.json').read_bytes())
    specs=config['provides'][API]['structured']
    assert config['version']=='1.9.0' and set(specs)==set(ALTERNATES) and 'src/award.ts' in config['scriptParts']
    sample=HERE/'demo.award'
    project=json.loads((sample/'mod.json').read_bytes())
    assert 'vk.save.branch@1' in project['requires']['capabilities']
    calls=[];expected=[];parts=[source,(sample/'src/main.ts').read_text('utf8')]
    for method,(alternate,old,new) in ALTERNATES.items():
        handler='alt'+method
        parts.append(alternate.replace('function alternate(', 'function '+handler+'('))
        assert source.count(old)==1
        target='@service/'+API+'::'+method+'(json)->json'
        signature=json.dumps([specs[method]['input'],specs[method]['output']],sort_keys=True,separators=(',',':'))
        fingerprint=hashlib.sha256(('pal4.service.json.v1:'+target+':'+signature).encode()).hexdigest()
        hook,=[h for h in project['hooks'] if h['target']==target]
        assert hook['fingerprint']==fingerprint and hook['phase']=='replace'
        for modified in (False,True):
            for name,args,want in vectors(method)(modified):
                assert set(args)==set(specs[name]['input']) and set(want)==set(specs[name]['output'])
                call=handler if modified and name==method else name
                calls.append(call+'('+json.dumps(args)+')')
                expected.append(want)
                if not modified and name==method:
                    calls.append(hook['handler']+'('+json.dumps(args)+')')
                    expected.append({'count':2} if method=='awardCount' else {'allowed':0})
    parts.append('console.log(JSON.stringify(['+','.join(calls)+']))')
    actual=json.loads(subprocess.check_output(['node','--input-type=commonjs-typescript'],
                      input='\n'.join(parts).encode(),timeout=20))
    for name,value,want in zip(calls,actual,expected,strict=True):
        if value!=want:raise ValueError((name,value,want))
    print('PASS offline decisions:',len(expected),'(not a signed or player run)')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('host',nargs='?',type=Path)
    p.add_argument('official',nargs='?',type=Path)
    p.add_argument('--offline',action='store_true')
    args=p.parse_args()
    source=(BASE/'src/award.ts').read_text('utf8')
    if args.offline:
        if args.host or args.official:p.error('offline excludes host options')
        offline(source)
    else:
        if not args.host or not args.official:p.error('specify host and official or --offline')
        from signed_rule_case import exercise
        for method,(alternate,old,new) in ALTERNATES.items():
            with TemporaryDirectory() as tmp:
                exercise(args.host.resolve(),args.official.resolve(),Path(tmp),None,api=API,
                         extension='test.award',method=method,alternate=alternate,
                         vectors=vectors(method),provider_source=source.replace(old,new))
