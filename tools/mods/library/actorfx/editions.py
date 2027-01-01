"""Verify five private actor projects and yield assemble.py compatible editions.

Call editions(root, upstream) with the sources.json entries mapping. Independently
re-verifies original P-256 releases, transformed source bytes, blocks and contract.
"""
import hashlib,json,re,struct,zlib,zipfile
from pathlib import Path
IDS=('beifeng7p.lm107_core','beifeng7p.lm107_pearsnow','beifeng7p.lm107_tripo','beifeng7p.skinpbr','beifeng7p.clothphysics')
CACHE='575fd01660c73ae22cecadf7bdad9b32b55a9f6cf33027b5f90ca7ff1400791e'
BODY='856af06c74a23984c4d5e2536b4e9aede41bf4c540c389e802a84faabad032d2'
CLOTH_DEP={IDS[3]:'>=0.6.4'}
UPGRADE={'schema':1,'clothSource':'0.3.0','clothVK':'0.3.1','skinVK':'>=0.6.4','pearVK':'0.2.5'}
def require(ok,msg):
 if not ok:raise ValueError(msg)
def read(p):return json.loads(p.read_text(encoding='utf-8-sig'))
def sha(p):
 with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def safe_file(root,member):
 require(isinstance(member,str) and re.fullmatch(r'content/[a-zA-Z0-9_.-]+',member),'invalid member')
 p=root/member
 require(not p.is_symlink() and p.is_file() and p.resolve().is_relative_to(root.resolve()),'missing project member')
 return p

def content_hash(root,store,key,member):
 path=safe_file(root,member)
 if key.startswith('stream/'):
  j=read(path);require(set(j)=={'schema','size','chunkSize','chunks'} and j['schema']==1 and isinstance(j['size'],int) and 0<j['size']<=512<<20 and j['chunkSize']==4<<20 and len(j['chunks'])==(j['size']+(4<<20)-1)//(4<<20),'bad stream descriptor')
  h=hashlib.sha256();remaining=j['size']
  for block in j['chunks']:
   require(isinstance(block,str) and re.fullmatch('[0-9a-f]{64}',block),'invalid block')
   src=store/block;expected=min(remaining,4<<20)
   require(not src.is_symlink() and src.is_file() and src.stat().st_size==expected and sha(src)==block,'bad block '+block)
   with src.open('rb') as f:
    while data:=f.read(1<<20):h.update(data)
   remaining-=expected
  require(remaining==0,'short stream');return h.hexdigest()
 if key.startswith('actors/'):
  data=path.read_bytes();require(len(data)>8 and data[:4]==b'P4Z1','bad actor envelope')
  n=struct.unpack_from('<I',data,4)[0];require(0<n<=32<<20,'actor size')
  dec=zlib.decompressobj();raw=dec.decompress(data[8:],n+1)
  require(len(raw)==n and dec.eof and not dec.unused_data,'actor deflate');return hashlib.sha256(raw).hexdigest()
 return sha(path)

TEXTURE_BUDGET={
   (IDS[0],'stream/actors/palactor/107/fitbody.png'):
    ('666e9aec63d403dc4b5985276b6a9e5bc0c84784e73d79a96f4aea4376c906c3','b36fd4638d0f1cd8887b6b32b45fd4732dc6dd99a875f41858f2ddb9cf324ae9'),
   (IDS[0],'stream/actors/palactor/107/fitlimb.png'):
    ('e5f284a2297e43b917769f0b666f912852904248b058af1b030b7abb67a27dfa','b557b7f675d210174ff8910d6237cc4d083f54074864b0cf27bdbd7b3129510b'),
   (IDS[1],'stream/actors/palactor/107/ps_gown.png'):
    ('d4a29c5c9d3f22357396f2d542ec4e3b016e5bbe13d4c26e96864cfd8d408c13','677570a2b62768df8f7d51f4fc6b9ed4ca97af4ece65af64e743fb68f83df5c8')}

def apply_repair(expected,repair):
 # Accept only the three explicitly audited private 2K conversions. The signed
 # source archive is still checked above, including its original member hashes.
 if repair is not None:
  mapping=TEXTURE_BUDGET
  allowed=[{'id':i,'key':k,'sourceSha256':old,'outputSha256':new} for (i,k),(old,new) in sorted(mapping.items())]
  require(repair=={'schema':1,'algorithm':'private-2k-linear-srgb-premultiplied-lanczos','textures':allowed},'unapproved texture repair')
  for (id,key),(old,new) in mapping.items():
   require(expected[id].get(key)==old,'signed original texture mismatch '+key)
   expected[id][key]=new

def published_edition(id,row,upgraded,repair):
 require(upgraded is None or upgraded==UPGRADE,'invalid dependency upgrade receipt')
 if upgraded and id==IDS[4]:
  require(row['version']=='0.3.0','unreviewed cloth source')
  return dict(row,portEdition=dict(version='0.3.1',pins={}))
 if upgraded and id==IDS[1]:
  require(row['version']=='0.2.3','unreviewed pear source')
  core='0.2.4' if repair else '0.2.3'
  return dict(row,portEdition=dict(version='0.2.5',pins={IDS[0]:core,IDS[4]:'0.3.1'}))
 if repair and id in IDS[:2]:
  require(row['version']=='0.2.3','unreviewed budget edition')
  return dict(row,portEdition=dict(version='0.2.4',pins={IDS[0]:'0.2.4'} if id==IDS[1] else {}))
 return row

def editions(root,upstream):
 root=Path(root).resolve(strict=True);store=root/'store';require(store.is_dir() and not store.is_symlink(),'invalid store');receipt=read(root/'receipt.json');require(receipt['schema']==1,'bad receipt')
 upgraded=receipt.get('dependencyUpgrade')
 require(upgraded is None or upgraded==UPGRADE,'invalid dependency upgrade receipt')
 expected={id:{} for id in IDS}
 for id in IDS:
  row=upstream[id];origin=receipt['source'][id]
  require(not row.get('unverified') and all(origin[k]==row[k] for k in ('name','version','author','sha256','feed','sourceKey')),'registry mismatch '+id)
  source=Path(receipt['archives'][id])
  require(source.is_file() and source.stat().st_size==row['size'] and sha(source)==row['sha256'],'source ZIP mismatch '+id)
  import p4mod
  info=p4mod.inspect_package(source);require(info['id']==id and info['version']==row['version'] and info['public_key']==row['sourceKey'],'source signature mismatch '+id)
  for item in info['files']:
   n=item['path'].lower();actor=n.startswith('gamedata/palactor/');skin=n.startswith('gamedata/skinpbr/') and id!=IDS[2];definition=n.endswith('/character.json') or n.endswith('/outfit.json')
   if not(actor or skin or definition):continue
   if actor:key='actors/palactor/'+n.removeprefix('gamedata/palactor/')
   else:key='actorfx/'+('core' if id==IDS[0] else 'pear')+'/'+n.removeprefix('gamedata/')
   if not actor or n.endswith('.png'):key='stream/'+key
   require(key not in expected[id],'duplicate source logical key');expected[id][key]=item['sha256'].lower()
 apply_repair(expected,receipt.get('textureRepair'))
 expected[IDS[1]]['stream/actorfx/pear/poses.cpvk']=CACHE
 for id in IDS:
  path=root/'projects'/id;require(path.is_dir() and not path.is_symlink() and path.resolve()==root/'projects'/id,'bad project path')
  m=read(path/'mod.json');row=upstream[id];origin=receipt['source'][id]
  require(m['id']==id and m['version']==row['version'] and m['author']==row['author'] and sha(path/'mod.json')==receipt['projects'][id],'project identity changed')
  require(m.get('origin')=={'id':id,**origin,'kind':'registered-rw-release-not-vk-signature'} and m.get('legacyPortSourceVersion')==row['version'],'signed origin changed')
  caps=['vk.resource.overlay@1']
  if receipt.get('requireRuntime'):
   if id in (IDS[1],IDS[4]):caps.append('vk.actorfx.cloth@1')
   if id in (IDS[1],IDS[3]):caps.append('vk.actorfx.skin@1')
  require(set(m)<= {'format','id','role','version','hostApi','author','name','description','origin','legacyPortSourceVersion','requires','resources','conflicts'} and m['format']==1 and m['role']=='extension' and m['hostApi']=='^1.0.0' and m['requires'].get('capabilities')==caps and set(m['requires'])<= {'capabilities','packages'},'unexpected executable or capability')
  if id==IDS[4] and upgraded:
   require(m['requires'].get('packages')==CLOTH_DEP,'cloth dependency changed')
  elif id!=IDS[1]:require(not m['requires'].get('packages'),'unexpected dependency')
  actual=m['resources'];special=set()
  if id==IDS[1]:special.add('rules/actorfx/pearsnow107')
  if id==IDS[3]:special.add('vfs/actorfx/libraries/skinpbr.json')
  if id==IDS[4]:special.add('vfs/actorfx/libraries/clothphysics.json')
  require(set(actual)==set(expected[id])|special,'resource coverage changed '+id)
  for key,digest in expected[id].items():require(content_hash(path,store,key,actual[key])==digest,'resource bytes changed '+key)
  if id==IDS[1]:
   cfg=read(safe_file(path,actual['rules/actorfx/pearsnow107']))
   require(cfg=={'schema':1,'actor':'107','bodyResource':'actors/palactor/107/107.dff','bodySha256':BODY,'bodyOwner':IDS[1],'coreOwner':IDS[0],'skinCoreOwner':IDS[0],'skinWearOwner':IDS[1],'character':'actorfx/core/cloth/beifeng7p.lm107_core/character.json','outfit':'actorfx/pear/cloth/beifeng7p.lm107_pearsnow/outfit.json','cache':'actorfx/pear/poses.cpvk','skinProfile':'actorfx/pear/skinpbr/profile.json','skinCoreBase':'actorfx/core/skinpbr/','skinWearBase':'actorfx/pear/skinpbr/','surfaceField':'surface107','sourceVersion':'0.2.3'},'actor binding changed')
   require(m['requires']['packages']=={IDS[0]:'0.2.3',IDS[3]:'0.6.4',IDS[4]:'0.3.0'} and m['conflicts']==[IDS[2]],'pear dependencies changed')
  if id==IDS[2]:require(m['conflicts']==[IDS[1]],'tripo conflict changed')
  if id in IDS[3:]:
   feature='skinpbr' if id==IDS[3] else 'clothphysics';key='vfs/actorfx/libraries/'+feature+'.json'
   require(read(safe_file(path,actual[key]))=={'schema':1,'feature':feature,'implementation':'host-native','source':id,'sourceVersion':row['version']},'library marker changed')
  # A manager must never accept different signed bytes at one version.
  # Keep the source receipt intact; revise only the portable distribution
  # manifests after verifying the exact three-member conversion above.
  row=published_edition(id,row,upgraded,receipt.get('textureRepair'))
  yield id,path,row
