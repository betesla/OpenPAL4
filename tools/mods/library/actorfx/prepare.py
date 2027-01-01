"""Build private VK author projects from five pinned, verified RW releases.
No original DLL is executed and no input archive/key is modified.
"""
import argparse,hashlib,json,re,struct,zlib,zipfile
from pathlib import Path

IDS=('beifeng7p.lm107_core','beifeng7p.lm107_pearsnow','beifeng7p.lm107_tripo','beifeng7p.skinpbr','beifeng7p.clothphysics')
CPVK_SHA='575fd01660c73ae22cecadf7bdad9b32b55a9f6cf33027b5f90ca7ff1400791e'
BLOCK=4<<20

def sha(path):
 with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def save(p,v):p.write_text(json.dumps(v,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
def check(c,m):
 if not c:raise ValueError(m)

def capabilities(id, require_runtime):
 result=['vk.resource.overlay@1']
 if require_runtime and id==IDS[1]:result.extend(('vk.actorfx.cloth@1','vk.actorfx.skin@1'))
 if require_runtime and id==IDS[3]:result.append('vk.actorfx.skin@1')
 if require_runtime and id==IDS[4]:result.append('vk.actorfx.cloth@1')
 return result

def build(root,registry,archive_dir,tripo,cache,require_runtime=False):
 import p4mod
 if root.exists():raise FileExistsError('output must be new')
 entries=json.loads(registry.read_text(encoding='utf8'))['entries'];inputs={};orig={}
 for id in IDS:
  row=entries[id];source=tripo if id.endswith('tripo') else archive_dir/(id+'-'+row['version']+'.p4mod.zip')
  check(source.is_file() and sha(source)==row['sha256'] and source.stat().st_size==row['size'],'wrong author ZIP: '+id)
  info=p4mod.inspect_package(source)
  check(info['id']==id and info['version']==row['version'] and info['public_key']==row['sourceKey'],'author signature/identity mismatch: '+id)
  inputs[id]=source;orig[id]={k:row[k] for k in ('name','version','author','sha256','feed','sourceKey')}
 check(cache.is_file() and sha(cache)==CPVK_SHA,'portable cache mismatch; run transcode.py')
 root.mkdir(parents=True);store=root/'store';store.mkdir();projects=root/'projects';projects.mkdir()
 manifests={}
 for id in IDS:
  row=entries[id];p=projects/id;(p/'content').mkdir(parents=True)
  manifests[id]={'format':1,'id':id,'role':'extension','version':row['version'],'hostApi':'^1.0.0',
    'author':row['author'],'name':row['name'],'description':{
     IDS[3]:'配套角色材质库：提供皮肤、眼部与织物的 VK 材质。需角色包，非原版 D3D9 着色器。',
     IDS[4]:'为角色服装提供按骨骼姿态采样的动态形变。需配套服装和缓存。'
    }.get(id,'VK 移植：'+row['description'].replace('仅限 Windows RW 1.1。','')),
    'origin':{'id':id,**{k:row[k] for k in ('name','version','author','sha256','feed','sourceKey')},'kind':'registered-rw-release-not-vk-signature'},
    'legacyPortSourceVersion':row['version'],
    'requires':{'capabilities':capabilities(id,require_runtime)},'resources':{}}
 def stream(id,key,src):
  h=hashlib.sha256();size=0;blocks=[]
  while True:
   b=src.read(BLOCK)
   if not b:break
   size+=len(b);h.update(b);digest=hashlib.sha256(b).hexdigest();path=store/digest
   if path.exists():check(path.read_bytes()==b,'block collision')
   else:path.write_bytes(b)
   blocks.append(digest)
  check(size>0,'empty resource');member='content/'+h.hexdigest()+'.json'
  save(projects/id/member,{'schema':1,'size':size,'chunkSize':BLOCK,'chunks':blocks})
  check(key not in manifests[id]['resources'],'duplicate logical resource');manifests[id]['resources'][key]=member
  return h.hexdigest(),size
 def actor(id,key,data):
  check(0<len(data)<=32<<20,'actor member size');h=hashlib.sha256(data).hexdigest();member='content/'+h+'.p4z'
  (projects/id/member).write_bytes(struct.pack('<4sI',b'P4Z1',len(data))+zlib.compress(data,9))
  check(key not in manifests[id]['resources'],'duplicate actor');manifests[id]['resources'][key]=member
 for id in IDS[:3]:
  with zipfile.ZipFile(inputs[id]) as z:
   meta=json.loads(z.read('mod.json'));records={x['path'].lower():x for x in meta['files']}
   for item in z.infolist():
    n=item.filename.lower();rec=records.get(n)
    if not rec:continue
    actorPath=n.startswith('gamedata/palactor/')
    skinPath=n.startswith('gamedata/skinpbr/') and id!=IDS[2]
    definition=n.endswith('/character.json') or n.endswith('/outfit.json')
    if not (actorPath or skinPath or definition):continue
    if actorPath:
     tail=n.removeprefix('gamedata/palactor/');check(re.fullmatch(r'[a-z0-9_]+/[a-z0-9_]+\.(png|dff|anm)',tail),'unsupported actor path')
     key='actors/palactor/'+tail
    else:
     folder='core' if id==IDS[0] else 'pear';key='actorfx/'+folder+'/'+n.removeprefix('gamedata/')
    if actorPath and not n.endswith('.png'):
     raw=z.read(item);check(hashlib.sha256(raw).hexdigest()==rec['sha256'].lower(),'actor hash');actor(id,key,raw)
    else:
     with z.open(item) as src:h,size=stream(id,'stream/'+key,src)
     check(h==rec['sha256'].lower() and size==rec['size'],'source member hash')
 with cache.open('rb') as f:stream(IDS[1],'stream/actorfx/pear/poses.cpvk',f)
 # The portable implementation lives in the host; installed libraries opt in to its use.
 for id,feature in ((IDS[3],'skinpbr'),(IDS[4],'clothphysics')):
  member='content/library.json';save(projects/id/member,{'schema':1,'feature':feature,'implementation':'host-native','source':id,'sourceVersion':entries[id]['version']})
  manifests[id]['resources']['vfs/actorfx/libraries/'+feature+'.json']=member
 p=projects/IDS[1];config={'schema':1,'actor':'107','bodyResource':'actors/palactor/107/107.dff','bodySha256':'856af06c74a23984c4d5e2536b4e9aede41bf4c540c389e802a84faabad032d2',
 'bodyOwner':IDS[1],'coreOwner':IDS[0],'skinCoreOwner':IDS[0],'skinWearOwner':IDS[1],
 'character':'actorfx/core/cloth/beifeng7p.lm107_core/character.json','outfit':'actorfx/pear/cloth/beifeng7p.lm107_pearsnow/outfit.json','cache':'actorfx/pear/poses.cpvk',
 'skinProfile':'actorfx/pear/skinpbr/profile.json','skinCoreBase':'actorfx/core/skinpbr/','skinWearBase':'actorfx/pear/skinpbr/','surfaceField':'surface107','sourceVersion':'0.2.3'}
 save(p/'content/config.json',config);manifests[IDS[1]]['resources']['rules/actorfx/pearsnow107']='content/config.json'
 manifests[IDS[1]]['requires']['packages']={IDS[0]:'0.2.3',IDS[3]:'0.6.4',IDS[4]:'0.3.0'}
 manifests[IDS[1]]['conflicts']=[IDS[2]];manifests[IDS[2]]['conflicts']=[IDS[1]]
 for id in IDS:save(projects/id/'mod.json',manifests[id])
 report={'schema':1,'source':orig,'archives':{id:str(path.resolve()) for id,path in inputs.items()},'requireRuntime':require_runtime,'portableCacheSha256':CPVK_SHA,'projects':{id:sha(projects/id/'mod.json') for id in IDS}}
 save(root/'receipt.json',report)
 return {id:len(manifests[id]['resources']) for id in IDS}
if __name__=='__main__':
 p=argparse.ArgumentParser()
 for name in ('out','registry','archive-dir','tripo','cache'):p.add_argument('--'+name,type=Path,required=True)
 p.add_argument('--require-runtime',action='store_true',help='require vk.actorfx cloth/skin capability on newer hosts')
 a=p.parse_args();print(json.dumps(build(a.out,a.registry,a.archive_dir,a.tripo,a.cache,a.require_runtime),ensure_ascii=False))
