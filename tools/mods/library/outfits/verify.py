"""Check converted bytes and resolve one outfit per actor, without starting a VM."""
import argparse,hashlib,json,shutil,struct,subprocess,sys,tempfile,zipfile,zlib
from pathlib import Path
HERE=Path(__file__).resolve().parent;sys.path.insert(0,str(HERE.parent/'legacy_ports'))
from recredit import members
import importlib.util
spec=importlib.util.spec_from_file_location("outfit_build",HERE/"build.py")
outfit=importlib.util.module_from_spec(spec);spec.loader.exec_module(outfit)
IDS,MODELS=outfit.IDS,outfit.MODELS

def run(*args):
 p=subprocess.run([str(x) for x in args],capture_output=True,timeout=120);r=json.loads(p.stdout)
 if p.returncode or not r.get('ok'):raise ValueError(str(r))
 return r['data']
p=argparse.ArgumentParser()
for name in ('raw','converted','host','base','out'):p.add_argument('--'+name,type=Path,required=True)
a=p.parse_args();out=a.out.resolve()
if out.exists():raise ValueError('Report must not exist')
r=json.loads((a.converted/'receipt.json').read_text(encoding='utf8'));baseTrust=json.loads((a.base/'trust.json').read_text(encoding='utf8'))
result={}
with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
 root=Path(tmp);lib=root/'library';lib.mkdir();shutil.copyfile(a.base/'library/pal4.base.p4mod',lib/'pal4.base.p4mod')
 for ident in IDS:
  entry=r['packages'][ident];pkg=a.converted/'packages'/(ident+'.p4mod');raw=pkg.read_bytes()
  if hashlib.sha256(raw).hexdigest()!=entry['vkDigest']:raise ValueError('Archive mismatch')
  trust={'pal4.base':baseTrust['pal4.base'],ident:entry['vkSigner']};(root/'trust.json').write_text(json.dumps(trust));shutil.copyfile(pkg,lib/pkg.name)
  inspected=run(a.host,'inspect',lib/pkg.name,root/'trust.json');files=members(raw)
  with zipfile.ZipFile(a.raw/(ident+'.zip')) as z:
   for logical,expected in entry['resources'].items():
    member=inspected['resources'][logical];packed=files[member]
    if packed[:4]!=b'P4Z1':raise ValueError('bad payload')
    decoded=zlib.decompress(packed[8:]);length=struct.unpack('<I',packed[4:8])[0]
    original=z.read('gamedata/PALActor/'+logical.split('/',2)[2])
    if len(decoded)!=length or decoded!=original or hashlib.sha256(decoded).hexdigest()!=expected:raise ValueError('payload changed')
  profile={'base':'pal4.base','enabled':[ident]};(root/'profile.json').write_text(json.dumps(profile))
  attempt=subprocess.run([str(a.host),'plan',str(lib),str(root/'trust.json'),str(root/'profile.json')],capture_output=True,timeout=120)
  answer=json.loads(attempt.stdout);plan=answer.get('data')
  if plan and any(plan['lock']['resources'].get(k)!=ident for k in entry['resources']):raise ValueError('resource owner mismatch')
  if not plan and answer.get('error',{}).get('code')!='actor.incomplete':raise ValueError('Unexpected plan failure: '+str(answer))
  result[ident]={'actor':MODELS[ident],'count':len(entry['resources']),'byteEqual':True,'plan':bool(plan),
                 'lockSha256':plan['lockSha256'] if plan else None,'diagnostic':answer.get('error')}
  (lib/pkg.name).unlink()
out.write_text(json.dumps({'packages':result,'scope':'signed inspection + byte equality and plan attempts; no visual or gameplay evidence'},indent=2),encoding='utf8')
print(json.dumps({'ok':True,'packages':len(result),'report':str(out)}))
