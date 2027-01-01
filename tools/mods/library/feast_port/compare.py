"""Verify signed 1.2.8 inputs against installed signed 1.2.9 without downloads."""
import argparse,hashlib,json,stat,zipfile
from pathlib import Path,PurePosixPath

def need(ok,msg):
 if not ok:raise ValueError(msg)
def sha(path):
 with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def read(path):return json.loads(path.read_bytes())
def local(root,name):
 parts=PurePosixPath(name).parts;need(parts and all(x not in ('','.','..') for x in parts) and '\\' not in name,'unsafe path')
 p=root
 for part in parts:
  p=p/part;i=p.lstat();need(not stat.S_ISLNK(i.st_mode) and not(getattr(i,'st_file_attributes',0)&stat.FILE_ATTRIBUTE_REPARSE_POINT),'linked input')
 need(p.is_file() and p.resolve().is_relative_to(root.resolve()),'missing input');return p

def compare(installed,releases,provenance,registry,upgrade_provenance):
 import p4mod
 row=read(registry)['entries']['beifeng7p.dance_stage'];raw=(installed/'mod.json').read_bytes();current=json.loads(raw)
 p4mod.verify_signature(raw,(installed/'mod.sig').read_bytes(),row['sourceKey']);need(current['id']=='beifeng7p.dance_stage' and current['version']==row['version'] and current['public_key']==row['sourceKey'],'wrong installed signature')
 curr={x['path'].lower():x for x in current['files']};need(len(curr)==len(current['files']),'duplicate current files')
 old=read(provenance);same=[];changed=[];missing=[];total=0
 for kind in ('stage','cast'):
  archive=releases/('beifeng7p.dance_'+kind+'-1.2.8.p4mod.zip')
  with zipfile.ZipFile(archive) as z:
   original=z.read('mod.json');info=json.loads(original);p4mod.verify_signature(original,z.read('mod.sig'),row['sourceKey'])
   need(hashlib.sha256(original).hexdigest()==old[kind]['manifest'] and info['id']=='beifeng7p.dance_'+kind and info['version']=='1.2.8','old signature/manifest differs')
   records={x['path'].lower():x for x in info['files']};need(len(records)==len(info['files']),'duplicate old files')
   for name,expected in old[kind]['members'].items():
    previous=records.get(name.lower());need(previous is not None and previous['sha256'].lower()==expected.lower(),'old provenance differs '+name)
    new=curr.get(name.lower())
    if new is None:missing.append(name);continue
    f=local(installed,new['path']);need(f.stat().st_size==new['size'] and sha(f)==new['sha256'].lower(),'installed file mismatch '+name);total+=f.stat().st_size
    (same if new['sha256'].lower()==expected.lower() else changed).append(name)
 need(not missing and changed==['gamedata/DanceNotices/credits.txt'],'unexpected changed/missing source')
 # P8 upgrade additionally consumed 160 repaired C02 walk clips, two role
 # DFFs and authored cup/jug data embedded in a different signed DLL.
 upgrade=read(upgrade_provenance);upgradeSame=[]
 for kind in ('stage','cast'):
  archive=releases/('beifeng7p.dance_'+kind+'-1.2.8.p4mod.zip')
  with zipfile.ZipFile(archive) as z:
   rawOld=z.read('mod.json');info=json.loads(rawOld);p4mod.verify_signature(rawOld,z.read('mod.sig'),row['sourceKey'])
   need(hashlib.sha256(rawOld).hexdigest()==upgrade[kind]['manifest'],'upgrade source manifest')
   records={x['path'].lower():x for x in info['files']}
   for name,expected in upgrade[kind]['members'].items():
    previous=records.get(name.lower());new=curr.get(name.lower());need(previous and new and previous['sha256'].lower()==expected.lower(),'upgrade source absent '+name)
    file=local(installed,new['path']);need(file.stat().st_size==new['size'] and sha(file)==new['sha256'].lower(),'upgrade installed mismatch '+name)
    if name.lower()!='bin/dance_springs.dll':
     need(new['sha256'].lower()==expected.lower(),'upgrade asset changed '+name);upgradeSame.append(name)
    else:
     oldDll=z.read(name);need(hashlib.sha256(oldDll).hexdigest()==expected.lower(),'old DLL digest')
     newDll=file.read_bytes();need(new['sha256'].lower()!=expected.lower(),'unexpected identical DLL')
     # Inspect only the static data already used by the earlier converter;
     # the publisher's native binary is never executed.
     segments=[('cup_vertices',0x8a6a0,84*20),('cup_indices',0x8ad30,84*2),('cup_texture',0x8add8,16384),('jug_vertices',0x8edd8,630*20),('jug_indices',0x91f10,630*2),('jug_texture',0x92400,16384)]
     anchor=oldDll[segments[0][1]:segments[0][1]+segments[0][2]];offset=newDll.find(anchor)
     need(offset>=0 and newDll.find(anchor,offset+1)<0,'prop anchor missing or ambiguous')
     delta=offset-segments[0][1]
     for label,start,size in segments:need(start+delta>=0 and oldDll[start:start+size]==newDll[start+delta:start+delta+size],'prop data changed '+label)
 need(len(upgradeSame)==162,'unexpected upgrade source count')
 # The five day/night venue camera paths in the installed release are exact
 # aliases; verify both real bytes before treating one conversion as both.
 for i in range(5):
  left=curr[f'gamedata/editdata/scene/q04/cn11/v0{i}.cam'];right=curr[f'gamedata/editdata/scene/q04/cn11y/v0{i}.cam']
  need(left['sha256']==right['sha256'] and sha(local(installed,left['path']))==left['sha256'] and sha(local(installed,right['path']))==right['sha256'],'venue camera differs')
 return {'schema':1,'originalId':current['id'],'installedVersion':current['version'],'signedManifestSha256':hashlib.sha256(raw).hexdigest(),'sourceArchiveSha256FromSignedFeed':row['sha256'],'sourceKey':row['sourceKey'],'p8ResourceVersion':'1.2.8','verifiedUnchanged':len(same),'changed':changed,'missing':missing,'installedBytesVerified':total,'newCreditsSha256':curr[changed[0].lower()]['sha256'].lower(),'upgradeUnchanged':len(upgradeSame),'nativeBinaryChanged':True,'propArraysEqualAfterRelocation':True,'propRelocationBytes':delta,'alternateCameraPairsIdentical':5}
if __name__=='__main__':
 p=argparse.ArgumentParser()
 for k in ('installed','releases','provenance','upgrade-provenance','registry','out'):p.add_argument('--'+k,required=True,type=Path)
 a=p.parse_args();need(not a.out.exists(),'output exists');r=compare(a.installed,a.releases,a.provenance,a.registry,a.upgrade_provenance);a.out.parent.mkdir(parents=True,exist_ok=True);a.out.write_text(json.dumps(r,ensure_ascii=False,indent=2)+'\n',encoding='utf8');print(json.dumps(r,ensure_ascii=False))
