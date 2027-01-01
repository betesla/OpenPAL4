"""Check provenance/blocks and yield a formal feast project for library assembly."""
import hashlib,json,os,re
from pathlib import Path
try:
 from .prepare import ID,OLD,source,inspect,members,transform,enhance
 from .compare import compare,need,sha,local,read
except ImportError:
 from prepare import ID,OLD,source,inspect,members,transform,enhance
 from compare import compare,need,sha,local,read

def editions(root,upstream):
 root=Path(root).resolve(strict=True);receipt=read(root/'receipt.json');need(receipt['schema']==1,'receipt schema');row=upstream[ID]
 need(not row.get('unverified') and all(receipt['source'][k]==row[k] for k in ('name','version','author','sha256','sourceKey','feed','feedSha256')),'upstream changed')
 need(source(Path(receipt['repo']),receipt['revision'],row)==receipt['source'],'author feed changed')
 registry=Path(receipt['registry']);reg=read(registry)['entries'][ID]
 need(all(reg[k]==row[k] for k in ('name','version','author','sha256','sourceKey','feed','feedSha256')),'registry mismatch')
 comparison=compare(Path(receipt['installed']),Path(receipt['releases']),Path(receipt['provenance']),registry,Path(receipt['upgradeProvenance']))
 need(comparison==receipt['sourceComparison'],'author source proof changed')
 archive=inspect(Path(os.environ['PAL4_MOD_HOST']),Path(receipt['p8Root']));files=members(archive)
 credits=local(Path(receipt['installed']),'gamedata/DanceNotices/credits.txt').read_bytes()
 oldCredits=read(Path(receipt['provenance']))['stage']['members']['gamedata/DanceNotices/credits.txt']
 project=root/'projects'/ID;need(project.is_dir() and not project.is_symlink() and project.resolve()==root/'projects'/ID,'invalid project')
 version=read(local(project,'mod.json'))['version']
 manifest,creditKey=transform(files,receipt['source'],credits,oldCredits,version=version)
 enhance(files,manifest,Path(receipt['installed']))
 need(read(project/'mod.json')==manifest,'manifest differs from verified conversion')
 names=set(manifest['resources'].values());names.add(manifest['entry'])
 for trial in manifest.get('trials',[]):
  names.add(trial['save']);
  if trial.get('preview'):names.add(trial['preview'])
 need(set(receipt['files'])==names|{'mod.json'} and receipt['creditsKey']==creditKey,'content receipt mismatch')
 creditName='content/'+hashlib.sha256(credits).hexdigest()+'.bin'
 for name in names:
  path=local(project,name);wanted=credits if name==creditName else files[name]
  if name.endswith(('.json','.ts')):need(b'local.feast' not in wanted,'legacy owner remains '+name)
  need(path.read_bytes()==wanted and sha(path)==receipt['files'][name],'project content differs '+name)
 need(sha(project/'mod.json')==receipt['files']['mod.json'],'manifest bytes changed')
 expected={}
 for key,member in manifest['resources'].items():
  if not key.startswith('stream/'):continue
  d=read(project/member);width=d['chunkSize'];size=d['size'];need(d['schema']==1 and 65536<=width<=8<<20 and width&(width-1)==0 and len(d['chunks'])==(size+width-1)//width,'bad stream descriptor')
  for h in d['chunks']:
   need(re.fullmatch('[0-9a-f]{64}',h),'bad block');length=min(size,width)
   need(h not in expected or expected[h]==length,'block length conflict');expected[h]=length;size-=length
  need(size==0,'stream truncated')
 need(expected==receipt['blocks'],'block receipt mismatch');store=root/'store';need(store.is_dir() and not store.is_symlink(),'bad store')
 for h,length in expected.items():
  path=local(store,h);need(path.stat().st_size==length and sha(path)==h,'corrupt block '+h)
 yield ID,project,row
