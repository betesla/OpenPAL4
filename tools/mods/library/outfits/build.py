"""Verify six pinned signed author archives and build six offline VK resources."""
import argparse,hashlib,json,re,stat,struct,subprocess,sys,zipfile,zlib
from pathlib import Path
HERE=Path(__file__).resolve().parent;MODS=HERE.parents[1];REPO=HERE.parents[3]
sys.path.insert(0,str(HERE.parent));from upstream import verify
IDS=('aither.lingsha_tiancan','aither.mengli_chanyou','aither.mengli_chanyou_nocape','aither.ziying_fur_original','aither.ziying_fur_navy','aither.ziying_summer')
MODELS={'aither.lingsha_tiancan':'103','aither.mengli_chanyou':'106','aither.mengli_chanyou_nocape':'106','aither.ziying_fur_original':'105','aither.ziying_fur_navy':'105','aither.ziying_summer':'105'}
def digest(data):return hashlib.sha256(data).hexdigest()
def run(args):
 r=subprocess.run([str(x) for x in args],capture_output=True,timeout=180)
 if r.returncode:raise RuntimeError((r.stderr or r.stdout).decode('utf8','replace')[:1800])
 d=json.loads(r.stdout)
 if not d.get('ok'):raise RuntimeError(str(d))
 return d['data']
def main():
 p=argparse.ArgumentParser(description=__doc__)
 for name in ('raw','feeds','host','key','out','cpk-tool','palactor'):p.add_argument('--'+name,type=Path,required=True)
 a=p.parse_args();raw=a.raw.resolve(strict=True);feeds=a.feeds.resolve(strict=True);key=a.key.resolve(strict=True);out=a.out.resolve()
 if out.exists() or out.is_relative_to(REPO) or out.is_relative_to(raw) or raw.is_relative_to(out) or key.is_relative_to(out):raise ValueError('Use a new external output')
 registry=json.loads((HERE.parent/'sources.json').read_bytes())['entries'];out.mkdir(parents=True);projects=out/'projects';projects.mkdir();packages=out/'packages';packages.mkdir();rows={}
 # The existing toolkit supports unpack, not single-member extraction. Use
 # only the caller's PALActor CPK in a fresh private temporary directory.
 import tempfile
 shadows={};originalBodies={}
 with tempfile.TemporaryDirectory(dir=out) as tmp:
  extracted=Path(tmp)/'palactor'
  proc=subprocess.run([str(a.cpk_tool),'unpack','--source-cpk',str(a.palactor.resolve(strict=True)),
                       '--output-dir',str(extracted)],capture_output=True,timeout=1200)
  if proc.returncode:raise ValueError('PALActor CPK unpack failed: '+proc.stderr.decode('utf8','replace')[:500])
  for model in ('103','105','106'):
   directory=extracted/model
   found=[f for f in directory.iterdir() if f.is_file() and f.name.lower()==model+'_shadow.dff'] if directory.is_dir() else []
   if len(found)!=1 or found[0].is_symlink():raise ValueError('Missing original PALActor CPK shadow '+model)
   blob=found[0].read_bytes()
   if not blob or len(blob)>32<<20:raise ValueError('Invalid original shadow '+model)
   shadows[model]=digest(blob)
   body=[f for f in directory.iterdir() if f.is_file() and f.name.lower()==model+'.dff']
   if len(body)!=1 or body[0].is_symlink() or not 0<body[0].stat().st_size<=32<<20:raise ValueError('Missing original actor body '+model)
   originalBodies[model]=digest(body[0].read_bytes())

 for ident in IDS:
  record=registry[ident];feedraw=(feeds/(ident+'.feed.json')).read_bytes();verify(feedraw,(feeds/(ident+'.feed.sig')).read_bytes(),record['sourceKey']);feed=json.loads(feedraw)
  if feed['id']!=ident or feed['public_key']!=record['sourceKey'] or any(feed[k]!=record[k] for k in ('version','sha256','size','author')):raise ValueError('Feed differs from registered release: '+ident)
  source=raw/(ident+'.zip');data=source.read_bytes()
  if len(data)!=feed['size'] or digest(data)!=feed['sha256']:raise ValueError('Archive mismatch '+ident)
  project=projects/ident;(project/'content').mkdir(parents=True);resources={};verified={}
  with zipfile.ZipFile(source) as z:
   entries=z.infolist()
   if len(entries)>32 or sum(x.file_size for x in entries)>32<<20:raise ValueError('Unsafe ZIP bounds')
   names=[x.filename.lower() for x in entries]
   if len(set(names))!=len(names):raise ValueError('Duplicate ZIP member')
   manifest_bytes=z.read('mod.json');manifest=json.loads(manifest_bytes);verify(manifest_bytes,z.read('mod.sig'),record['sourceKey'])
   if (manifest.get('id'),manifest.get('version'),manifest.get('public_key'))!=(ident,record['version'],record['sourceKey']):raise ValueError('Wrong signed manifest')
   declared={f['path'].lower():f for f in manifest['files']}
   if len(declared)!=len(manifest['files']):raise ValueError('Duplicate manifest path')
   for item in entries:
    name=item.filename.lower()
    if name in ('mod.json','mod.sig'):continue
    if item.is_dir() or not item.filename.isascii() or item.flag_bits&1 or stat.S_IFMT(item.external_attr>>16) not in (0,stat.S_IFREG):raise ValueError('Unsafe ZIP member')
    match=re.fullmatch(r'gamedata/palactor/([a-z0-9_-]+)/([a-z0-9_-]+\.(?:dff|png))',name)
    if not match or match.group(1)!=MODELS[ident]:raise ValueError('Unsupported authored member '+name)
    content=z.read(item);d=digest(content);entry=declared.get(name)
    if not entry or entry['size']!=len(content) or entry['sha256'].lower()!=d:raise ValueError('Member signature mismatch')
    target='content/'+d+'.p4z';(project/target).write_bytes(b'P4Z1'+struct.pack('<I',len(content))+zlib.compress(content,9))
    logical='actors/palactor/'+match.group(1)+'/'+match.group(2);resources[logical]=target;verified[logical]=d
   if len(verified)!=len(declared):raise ValueError('Manifest members missing')
  origin={k:record[k] for k in ('name','version','author','sha256','feed','sourceKey')};origin['id']=ident
  mod={'format':1,'id':ident,'role':'extension','version':record['version'],'hostApi':'^1.0.0','name':record['name'],'author':record['author'],
       'description':record['description'],'origin':origin,'resources':resources,'originalActorShadow':{MODELS[ident]:{'shadow':shadows[MODELS[ident]],'body':originalBodies[MODELS[ident]]}},'requires':{'capabilities':['vk.resource.overlay@1']}}
  (project/'mod.json').write_text(json.dumps(mod,ensure_ascii=False,indent=2),encoding='utf8')
  result=run([sys.executable,'-B',MODS/'build.py',project,packages/(ident+'.p4mod'),'--host',a.host,'--key',key])
  rows[ident]={'source':origin,'vkDigest':result['digest'],'vkSigner':result['publicKey'],'resources':verified,'actor':MODELS[ident],'originalShadowSha256':shadows[MODELS[ident]],'originalBodySha256':originalBodies[MODELS[ident]]}
 (out/'receipt.json').write_text(json.dumps({'schema':1,'packages':rows,'scope':'signed resource conversion; no visual or gameplay verification'},ensure_ascii=False,indent=2),encoding='utf8')
 print(json.dumps({'ok':True,'packages':len(rows),'output':str(out)}))
if __name__=='__main__':main()
