"""Create a private CLI install and check every signed actor resource provider."""
import argparse, json, shutil, subprocess
from pathlib import Path

MODELS=('106','107','106j15','106j16_j17')
def run(host, base, artifacts, output, public):
    output.mkdir(parents=True, exist_ok=False); lib=output/'library';lib.mkdir()
    shutil.copy2(base/'library/pal4.base.p4mod',lib/'pal4.base.p4mod')
    ids=['local.lm107_'+m for m in MODELS]
    for name in ids: shutil.copy2(artifacts/(name+'.p4mod'),lib/(name+'.p4mod'))
    orig=json.loads((base/'trust.json').read_text(encoding='utf8'))
    trust={'pal4.base':orig['pal4.base'],**{name:public for name in ids}}
    (output/'trust.json').write_text(json.dumps(trust,indent=2)+'\n',encoding='utf8')
    def call(label, args, success=True):
        p=subprocess.run([str(host),*map(str,args)],capture_output=True,text=True,encoding='utf8')
        result=json.loads(p.stdout); (output/(label+'.json')).write_text(json.dumps(result,indent=2)+'\n',encoding='utf8')
        if bool(result.get('ok')) != success: raise RuntimeError(f'{label}: {p.stdout} {p.stderr}')
        return result
    for name in ids: call('verify-'+name,['inspect',lib/(name+'.p4mod'),output/'trust.json'])
    for label,enabled in [('base',[]),('all',ids),('disabled',[])]:
        profile={'base':'pal4.base','enabled':enabled};path=output/(label+'-profile.json');path.write_text(json.dumps(profile,indent=2)+'\n',encoding='utf8')
        plan=call(label+'-plan',['plan',lib,output/'trust.json',path])
        if label=='all':
            lock=plan['data']['lock'];resources=lock.get('resources',{})
            for model,name in zip(MODELS,ids):
                relevant={k:v for k,v in resources.items() if k.startswith('actors/palactor/'+model+'/')}
                if len(relevant)!={'106':51,'107':49,'106j15':11,'106j16_j17':11}[model] or any(v!=name for v in relevant.values()): raise ValueError('wrong resource coverage: '+model)
            (output/'profile.json').write_text(json.dumps(profile,indent=2)+'\n',encoding='utf8')
            call('all-apply',['apply',lib,output/'trust.json',path,output/'profile.lock'])
            call('all-replay',['replay',lib,output/'trust.json',path,output/'profile.lock'])
        else:
            resources=plan['data']['lock'].get('resources',{})
            if any(str(v) in ids for v in resources.values()): raise ValueError('disabled package still selected')
    print('Verified CLI installation, 122 actor ownership entries and disable; root:',output)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--host',type=Path,required=True);p.add_argument('--base',type=Path,required=True);p.add_argument('--artifacts',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--public',required=True);a=p.parse_args();run(a.host,a.base,a.artifacts,a.output,a.public)
