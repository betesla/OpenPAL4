"""Create a same-volume immutable derivative with the source-required cloth dependency.

No input is modified; existing content blocks are hard-linked and must remain
immutable. Author packages are reverified before and after making the copy.
"""
import argparse,json,os,shutil,stat
from pathlib import Path
from editions import IDS,CLOTH_DEP,UPGRADE,editions,read,sha,require

def regular(path):
 s=path.lstat();attrs=getattr(s,'st_file_attributes',0)
 require(stat.S_ISREG(s.st_mode) and not (attrs & getattr(stat,'FILE_ATTRIBUTE_REPARSE_POINT',0)),'linked or nonregular source: '+str(path))

def upgrade(source,registry,out):
 source=source.resolve(strict=True);out=out.absolute();parent=out.parent.resolve(strict=True)
 require(not out.exists() and not out.is_symlink() and out.parent==parent,'output must be new under real parent')
 require(not out.is_relative_to(source) and not source.is_relative_to(out),'source/output overlap')
 entries=read(registry)['entries'];receipt=read(source/'receipt.json')
 require(receipt.get('dependencyUpgrade') is None,'already upgraded')
 # This re-verifies source author signatures, per-member digests and receipt.
 list(editions(source,entries))
 made=False
 try:
  out.mkdir();made=True
  for rootname in ('projects','store'):
   root=source/rootname;st=root.lstat()
   require(stat.S_ISDIR(st.st_mode) and not getattr(st,'st_file_attributes',0)&getattr(stat,'FILE_ATTRIBUTE_REPARSE_POINT',0),'bad source tree')
   for parentdir,dirs,files in os.walk(root,followlinks=False):
    current=Path(parentdir)
    for name in dirs:
     d=current/name;st=d.lstat()
     require(stat.S_ISDIR(st.st_mode) and not getattr(st,'st_file_attributes',0)&getattr(stat,'FILE_ATTRIBUTE_REPARSE_POINT',0),'linked source directory')
    dest=out/current.relative_to(source);dest.mkdir(parents=True,exist_ok=True)
    for name in files:
     src=current/name;regular(src);dst=dest/name
     if name=='mod.json':shutil.copyfile(src,dst)
     else:
      try:os.link(src,dst)
      except OSError as e:raise RuntimeError('hardlinks require the same volume; no copying was attempted') from e
  cloth=out/'projects'/IDS[4]/'mod.json';manifest=read(cloth)
  require(not manifest['requires'].get('packages'),'unexpected source dependency')
  manifest['requires']['packages']=dict(CLOTH_DEP)
  cloth.write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
  receipt['projects'][IDS[4]]=sha(cloth);receipt['dependencyUpgrade']=dict(UPGRADE)
  (out/'receipt.json').write_text(json.dumps(receipt,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
  list(editions(out,entries))
  return {'source':str(source),'out':str(out),'clothVK':'0.3.1','pearVK':'0.2.5','skin':CLOTH_DEP,'sourceFilesWritten':False}
 except BaseException:
  if made:shutil.rmtree(out)
  raise

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--source',required=True,type=Path);p.add_argument('--registry',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args()
 print(json.dumps(upgrade(a.source,a.registry,a.out),ensure_ascii=False,indent=2))
if __name__=='__main__':main()
