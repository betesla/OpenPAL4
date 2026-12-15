"""Prepare a local-only nxlink payload from verified user cache and a runtime NRO."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

MEMBERS=('environment/clip.p4s','environment/clipNA.p4s','environment/sky.p4s')
def prepare(root,proof_path,runtime,output):
    manifest_path=root/'manifest.json';manifest=json.loads(manifest_path.read_text(encoding='utf-8-sig'))
    proof=json.loads(proof_path.read_text(encoding='utf-8-sig'))
    if not proof.get('passed') or proof.get('manifest_sha256')!=hashlib.sha256(manifest_path.read_bytes()).hexdigest():
        raise ValueError('Missing matching original-package verification')
    if (manifest['world'],manifest['scene'])!=('Q01','Q01'):
        raise ValueError('This update payload is scoped to Q01/Q01')
    entries=[]
    for name in (*MEMBERS,'pal4_test.nro','arena.p4d'):
        source=runtime if name=='pal4_test.nro' else root/name
        data=source.read_bytes();digest=hashlib.sha256(data).hexdigest()
        if name!='pal4_test.nro':
            matching=[e for e in manifest['cache_members'] if e['member']==name]
            if len(matching)!=1 or matching[0]['sha256']!=digest or matching[0]['bytes']!=len(data):
                raise ValueError('Cache does not match verified manifest: '+name)
        elif len(data)<0x80 or data[0x10:0x14]!=b'NRO0':
            raise ValueError('Invalid runtime NRO')
        member=name if name=='pal4_test.nro' else 'PAL4/cache/arena/Q01/Q01/'+name
        entries.append((source,member,digest,len(data)))
    # Validate every input before creating or replacing any output files.
    if output.exists():raise ValueError('Use a new local output directory')
    output.mkdir(parents=True)
    romfs=output/'romfs';payload=romfs/'payload'
    for source,member,_,_ in entries:
        target=payload/member;target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,target)
    (romfs/'files.txt').write_text(''.join(f'{digest} {member}\n' for _,member,digest,_ in entries),encoding='ascii')
    report={'contains_user_assets':True,'runtime_release_asset_free':False,'files':[{'member':member,'sha256':digest,'bytes':size} for _,member,digest,size in entries]}
    (output/'LOCAL_ONLY.json').write_text(json.dumps(report,indent=2),encoding='utf8')
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('root','proof','runtime','output'):p.add_argument(name,type=Path)
    a=p.parse_args();r=prepare(a.root,a.proof,a.runtime,a.output);print('Prepared',len(r['files']),'local-only files; do not publish this payload.')
