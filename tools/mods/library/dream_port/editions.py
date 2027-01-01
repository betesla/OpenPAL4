"""Verify migrated works and yield (id, project, upstream) for library assembly."""
import json,os
from pathlib import Path
try:
 from .prepare import transform_trial,IDS,P8,sha,inspect,members,verify_sources,require,transform_director
except ImportError:
 from prepare import transform_trial,IDS,P8,sha,inspect,members,verify_sources,require,transform_director

def editions(root,upstream):
 root=Path(root).resolve(strict=True);receipt=json.loads((root/'receipt.json').read_text(encoding='utf8'))
 require(receipt['schema']==1,'bad conversion receipt')
 repo=Path(receipt['repo']);p8=Path(receipt['p8Root']);host=Path(os.environ['PAL4_MOD_HOST'])
 source=verify_sources(repo,receipt['revision'],upstream)
 require(source==receipt['source'],'author source changed')
 for id in IDS:
  path=root/'projects'/id;require(path.is_dir() and not path.is_symlink() and path.resolve()==root/'projects'/id,'invalid project')
  archive=p8/'library'/(id+'.p4mod');info=inspect(host,archive,p8/'trust.json');version,digest,newVersion=P8[id]
  require(info['id']==id and info['version']==version and info['digest']==digest and sha(archive.read_bytes())==digest,'P8 signature/digest changed')
  old=members(archive);orig=json.loads(old['mod.json']);m=json.loads((path/'mod.json').read_text(encoding='utf8'))
  expected=dict(orig);expected.pop('functions',None);expected.update(version=newVersion,author=upstream[id]['author'],name=upstream[id]['name'],origin={'id':id,**source[id],'kind':'registered-rw-release-not-vk-signature'},legacyPortVersion=version,legacyPortSourceVersion=upstream[id]['version'])
  if id==IDS[0]:old.update(transform_trial(expected,old,repo,receipt['revision']))
  require(m==expected,'project manifest changed')
  names=set(m['resources'].values())
  for trial in m.get('trials',[]):
   names.add(trial['save'])
   if trial.get('preview'):names.add(trial['preview'])
  if m.get('entry'):names.add(m['entry'])
  require(set(receipt['projects'][id])==names|{'mod.json'},'receipt coverage mismatch')
  for name in names:
   f=path/name;require(not f.is_symlink() and f.is_file() and f.resolve().is_relative_to(path.resolve()) and name in old,'missing project content')
   wanted=old[name]
   if id==IDS[1] and name==m.get('entry'):
    wanted=transform_director(wanted.decode('utf8')).encode('utf8')
   require(f.read_bytes()==wanted and sha(f.read_bytes())==receipt['projects'][id][name],'P8 converted content changed: '+name)
  require(sha((path/'mod.json').read_bytes())==receipt['projects'][id]['mod.json'],'manifest bytes changed')
  yield id,path,upstream[id]
