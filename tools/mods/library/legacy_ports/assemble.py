"""Offline verify and assemble the five historical P8 ports without executing guests."""
import argparse,hashlib,json,re,shutil,subprocess,sys
from pathlib import Path
HERE=Path(__file__).resolve().parent
REPO=HERE.parents[3]
MAP=json.loads((HERE/'mapping.json').read_text(encoding='utf8'))

def sha(path):
 h=hashlib.sha256()
 with path.open('rb') as f:
  for chunk in iter(lambda:f.read(1024*1024),b''):h.update(chunk)
 return h.hexdigest()
def read(path):return json.loads(path.read_text(encoding='utf-8-sig'))
def call(host,*args):
 proc=subprocess.run([str(host),*map(str,args)],capture_output=True,timeout=180)
 try: reply=json.loads(proc.stdout)
 except ValueError as e:raise RuntimeError('Native host returned invalid JSON') from e
 if proc.returncode or not reply.get('ok'):raise RuntimeError('Native host rejected: '+str(reply.get('error')))
 return reply['data']
def inspect(host,source,registry):
 trust=read(source/'trust.json');profile=read(source/'profile.json');rows={}
 works=MAP['works'];expected={MAP['base']['package']:MAP['base'],**{x['package']:x for x in works}}
 if profile.get('base')!='pal4.base' or set(profile.get('enabled',[]))!=set(expected)-{'pal4.base'}:
  raise ValueError('Expected exactly the five historical P8 ports')
 for name,spec in expected.items():
  archive=source/'library'/(name+'.p4mod')
  if archive.is_symlink() or not archive.is_file():raise ValueError('Missing signed package '+name)
  m=call(host,'inspect',archive,source/'trust.json');actual=sha(archive)
  version=spec.get('portVersion',spec.get('version'))
  if m.get('id')!=name or m.get('version')!=version or m.get('digest')!=actual or len(m.get('resources',{}))!=spec['resources']:
   raise ValueError('Historical port identity or resource count changed: '+name)
  if name not in trust:raise ValueError('Missing signer '+name)
  rows[name]={'portVersion':version,'sha256':actual,'signer':trust[name],'resources':len(m['resources']),'requires':m.get('requires',{})}
 for work in works:
  origin=registry[work['source']]
  if origin['version']!=work['sourceVersion'] or origin['author']!='北风7P':raise ValueError('Registry drift: '+work['source'])
  rows[work['package']]['source']={k:origin.get(k) for k in ('name','version','author','sha256','size','feed')}
  rows[work['package']]['historicalInput']={k:work[k] for k in ('portSourceVersion','resourceSourceVersion') if k in work}
 plan=call(host,'plan',source/'library',source/'trust.json',source/'profile.json')
 return {'packages':rows,'profile':profile,'lock':plan['lock'],'lockSha256':plan['lockSha256'],'blocks':plan['streams']}

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--host',type=Path,required=True);p.add_argument('--source',type=Path,required=True)
 p.add_argument('--store',type=Path,required=True,help='local signed-descriptor block store');p.add_argument('--output',type=Path,required=True)
 p.add_argument('--audit-only',action='store_true',help='verify source, registry and blocks; write only compact report')
 a=p.parse_args();source=a.source.resolve(strict=True);store=a.store.resolve(strict=True);out=a.output.resolve()
 if out.exists() or out.is_relative_to(REPO) or a.host.resolve().is_relative_to(out) or source.is_relative_to(out) or store.is_relative_to(out):raise ValueError('Use a new external output, separate from inputs')
 report=inspect(a.host,source,read(HERE.parent/'sources.json')['entries']); blocks=report.pop('blocks')
 if not isinstance(blocks,dict):raise ValueError('Unexpected stream plan')
 missing=[];total=0
 for name,size in blocks.items():
  if not re.fullmatch('[0-9a-f]{64}',name) or not isinstance(size,int) or size<1:raise ValueError('Bad block plan')
  file=store/name
  if file.is_symlink() or not file.is_file() or file.stat().st_size!=size or sha(file)!=name:missing.append(name)
  total+=size
 if missing:raise ValueError(f'Missing or corrupt signed blocks: {len(missing)}, first {missing[:3]}')
 out.mkdir(parents=True)
 if not a.audit_only:
  root=out/'profile';lib=root/'library';lib.mkdir(parents=True);dest=out/'store';dest.mkdir()
  for name,entry in report['packages'].items():
   src=source/'library'/(name+'.p4mod');target=lib/src.name;shutil.copyfile(src,target)
   if sha(target)!=entry['sha256']:raise ValueError('Copy changed: '+name)
  for name in blocks:
   target=dest/name;shutil.copyfile(store/name,target)
   if sha(target)!=name:raise ValueError('Block changed: '+name)
  for name,value in (('trust.json',read(source/'trust.json')),('profile.json',report['profile']),('profile.lock',report['lock'])):
   (root/name).write_text(json.dumps(value,ensure_ascii=False,separators=(',',':')),encoding='utf8')
  again=call(a.host,'plan',lib,root/'trust.json',root/'profile.json')
  if again['lock']!=report['lock'] or again['streams']!=blocks:raise ValueError('Copied profile changed')
 report['blocks']={'count':len(blocks),'bytes':total,'allSha256Verified':True}
 report['scope']='native signature and plan only; no guest code, gameplay, rendering or completeness evidence'
 (out/'receipt.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf8')
 print(json.dumps({'ok':True,'packages':len(report['packages']),'blocks':len(blocks),'output':str(out)},ensure_ascii=False))
if __name__=='__main__':main()
