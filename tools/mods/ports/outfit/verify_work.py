"""Real signed multi-package work versus an independently signed actor bundle.
Requires a host that supports work and resourceFamilies.
"""
import argparse, hashlib, json, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'manager'))
from manager import Manager, ManagerError
from works import Works

def main(a):
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
    m=Manager(out/'manager',a.host);w=Works(m)
    basekey=json.loads((a.base/'trust.json').read_text())['pal4.base']
    swimkey=json.loads(a.swim_trust.read_text())['demo.swim']
    m.trust_package('official','pal4.base',basekey);m.trust_package('swim','demo.swim',swimkey)
    m.trust_author('local','local.',a.public)
    m.install_batch([{'id':'pal4.base','author':'official','path':a.base/'library/pal4.base.p4mod'},
                     {'id':'demo.swim','author':'swim','path':a.swim}],approved_authors=['official','swim'])
    ids=['local.lm107_'+x for x in ('106','107','106j15','106j16_j17')];entries=[];packages=[]
    for name in ids:
        path=a.packages/(name+'.p4mod')
        with path.open('rb') as stream:
            sha=hashlib.file_digest(stream,'sha256').hexdigest()
        entries.append({'id':name,'author':'local','path':path,'sha256':sha,'version':'0.1.32'})
        packages.append({'id':name,'version':'0.1.32','sha256':sha})
    work={'id':'local.lm107','version':'0.1.32','packages':packages};w.install(work,entries)
    profile=w.profile({'base':'pal4.base','enabled':['demo.swim']},'local.lm107',True)
    try:m.preview(profile)
    except ManagerError as e:
        if e.diagnostic.get('cause',{}).get('code')!='resource.choice': raise
    else:raise AssertionError('unresolved conflict unexpectedly accepted')
    families=w.families('local.lm107');profile['resourceFamilies']=families
    candidate=m.preview(profile);lock=candidate['plan']['lock'];resources=lock['resources']
    for prefix,owner in families.items():
        keys=[key for key in resources if key.startswith(prefix)]
        if len(keys)!={'106':51,'107':49,'106j15':11,'106j16_j17':11}[prefix.split('/')[-2]] or any(resources[key]!=owner for key in keys):raise AssertionError('wrong work family '+prefix)
    m.activate(candidate)
    swapped=dict(profile);swapped['resourceFamilies']={prefix:'demo.swim' for prefix in families}
    other=m.preview(swapped)
    for prefix in families:
        if any(owner!='demo.swim' for key,owner in other['plan']['lock']['resources'].items() if key.startswith(prefix)):raise AssertionError('wrong swim family')
    m.activate(other);m.rollback()
    partial=w.profile(profile,'local.lm107',False);partial.pop('resourceFamilies',None)
    disabled=m.preview(partial)
    if any(str(v).startswith('local.lm107_') for v in disabled['plan']['lock']['resources'].values()):raise AssertionError('disabled work selected')
    (out/'result.json').write_text(json.dumps({'resources':122,'families':families,'work':work,'workRoot':candidate['root'],'swimRoot':other['root'],'disabledRoot':disabled['root'],'conflictRejected':True,'rollback':True},indent=2)+'\n')
    print('PASS: 122 actor resources, conflict, both complete works, profile rollback and disable')
if __name__=='__main__':
    p=argparse.ArgumentParser();
    for key in ('host','base','swim','swim-trust','packages','output'):p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--public',required=True);main(p.parse_args())
