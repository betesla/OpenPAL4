"""Merge only the authenticated descriptor-selected blobs into a fresh stage.
No hard links, no INODE reuse, no discovery in shared stores."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import tempfile
from adaptive_layout import ID, BASE, BLOCK, tree, check

PIN = "327ab68f39fce628bba0dc54e2f3ba7aca06be28483fe09bcdb804743a6d2496"

def copy(base,delta,out):
    check(not out.exists() and not out.is_symlink(),'new output required')
    check(not any(out.resolve().is_relative_to(path.resolve()) for path in (base,delta)), 'output nested in input')
    check(tree(base/ID)==BASE and tree(delta/ID)==PIN,'project metadata hash mismatch')
    out.parent.mkdir(exist_ok=True,parents=True)
    count=size=0
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        work=Path(tmp)/'copy'
        project=work/ID
        shutil.copytree(delta/ID,project)
        check(tree(project)==PIN,'copied project changed')
        store=work/'store'
        store.mkdir()
        info=json.loads((project/'mod.json').read_bytes())
        selected={}
        for key,member in info['resources'].items():
            if not key.startswith('stream/'):continue
            receipt=project/member
            check(receipt.resolve().is_relative_to(project.resolve()),key)
            data=json.loads(receipt.read_bytes())
            check(data['schema']==1 and data['chunkSize']==BLOCK and
                  0<data['size']<=32<<20 and len(data['chunks'])==(data['size']+BLOCK-1)//BLOCK,key)
            for i,digest in enumerate(data['chunks']):
                expected=min(BLOCK,data['size']-i*BLOCK)
                check(re.fullmatch('[0-9a-f]{64}',digest) and selected.setdefault(digest,expected)==expected,key)
        for digest,expected in sorted(selected.items()):
            folder=delta/'store' if (delta/'store'/digest).exists() else base/'store'
            source=folder/digest
            check(not source.is_symlink() and source.is_file() and source.stat().st_size==expected and
                  source.resolve().parent==folder.resolve(),digest)
            data=source.read_bytes()
            check(len(data)==expected and hashlib.sha256(data).hexdigest()==digest,digest)
            target=store/digest
            with target.open('xb') as f:f.write(data)
            check(target.stat().st_nlink==1 and hashlib.sha256(target.read_bytes()).hexdigest()==digest,digest)
            count+=1;size+=expected
        check(not out.exists() and not out.is_symlink(),'output already present')
        work.rename(out)
    print('adaptive stage OK',out,count,'blocks',size,'bytes',PIN)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for k in ('base','delta','out'):parser.add_argument('--'+k,type=Path,required=True)
    copy(**vars(parser.parse_args()))
