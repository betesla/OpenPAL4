"""Upgrade verified project data and normalize dense animation links, never run author code."""
import argparse
from pathlib import Path
import json,hashlib
from policy import DATABASE,encode,project_combat,upgrade

PREVIOUS={
    "1.2.4":"d1c2b1c5d5f702eab64029596064f103272fdce732ee04c80b01b1edc807586b",
    "1.2.6":"69f8c9914d13d3cda8aab85abaf5371a0c83415611eec6725f40b2a2feb883d2",
    "1.2.7":"fcee4aa8b12e5dd6508aa26d84fcaf828481ef8dc8a87e111a10c88421ea4917",
}
ID="shizi.pal3_battle_demo"
HERE=Path(__file__).resolve().parent
def sha(data):return hashlib.sha256(data).hexdigest()
def pin(files):return sha(json.dumps(files,sort_keys=True).encode())
def check(ok,why):
    if not ok:raise ValueError(why)
def validate_local(source):
    check(source.is_file() and not source.is_symlink() and source.resolve()==source.absolute(),str(source))
def read_combat(source,release,raw):
    import sys
    sys.path.insert(0,str(HERE.parent/"gameplays"))
    from convert import parse
    from restore import verify
    def read(name,maximum):
        path=source/name
        validate_local(path)
        check(0<path.stat().st_size<=maximum,"invalid local file: "+name)
        return path.read_bytes()
    manifest=read("mod.json",4<<20)
    check(manifest==raw,"different source manifest")
    signed=verify(release,manifest,read("mod.sig",64))
    matches=[r for r in signed["files"] if r["path"]==DATABASE]
    check(len(matches)==1,"ambiguous combat database")
    db=read(DATABASE,1<<20)
    check(len(db)==matches[0]["size"] and sha(db)==matches[0]["sha256"],"combat database drift")
    return project_combat(db,parse)

def build(old,code,combat):
    receipt=json.loads((old/"timeline.json").read_bytes())
    hashes=receipt["files"]
    digest=pin(hashes)
    check(digest in PREVIOUS.values(),"unrecognized timeline project")
    root=old/"projects"/ID
    def take(name):
        validate_local(root/name)
        data=(root/name).read_bytes()
        check(sha(data)==hashes[name],"modified previous file: "+name)
        return data
    mod=json.loads(take("mod.json"))
    check(PREVIOUS.get(mod["version"])==digest,"unexpected previous revision")
    controller=json.loads(take("content/director.json"))
    table=take("src/main.ts").split(b"\nconst DATA:any=",1)[1]
    check(table.endswith(b";\n") and sha(table[:-2])==receipt["policy"],"unexpected data")
    profile=json.loads(table[:-2])
    profile["combat"]=combat
    revised=encode(profile)
    receipt["policy"]=sha(revised)
    changes=upgrade(receipt["source"],mod,controller)
    changes["src/main.ts"]=code+b"\nconst DATA:any="+revised+b";\n"
    hashes.update({k:sha(v) for k,v in changes.items()})
    return changes,receipt
def canonical_motion(old, changes, receipt, store):
    import sys
    sys.path.insert(0,str(HERE.parent))
    from converters.anm import dense_cycles
    root=old/"projects"/ID
    files=receipt["files"]
    resources=json.loads(changes["mod.json"])["resources"]
    changed=set()
    for key,name in resources.items():
        if not key.endswith(".anm") or name in changed:continue
        path=root/name
        validate_local(path)
        original=path.read_bytes()
        check(sha(original)==files[name],"unverified animation member")
        if key.startswith("stream/"):
            spec=json.loads(original)
            size=spec["chunkSize"]
            check(size==4194304 and 0<spec["size"]<=72_000_032,"invalid animation size")
            blocks=[]
            for digest in spec["chunks"]:
                block=old/"store"/digest
                validate_local(block)
                data=block.read_bytes()
                check(sha(data)==digest,"corrupt animation block")
                blocks.append(data)
            raw=b"".join(blocks)
            check(len(raw)==spec["size"],"incomplete motion")
            canonical=dense_cycles(raw)
            chunks=[]
            for i in range(0,len(canonical),size):
                data=canonical[i:i+size]
                digest=sha(data)
                if digest!=spec["chunks"][i//size]:
                    target=store/digest
                    if target.exists():check(sha(target.read_bytes())==digest,"store collision")
                    else:target.write_bytes(data)
                chunks.append(digest)
            changes[name]=encode(dict(spec,chunks=chunks))
        else:
            check(key.startswith("vfs/"),"unrecognized ANM resource")
            changes[name]=dense_cycles(original)
        files[name]=sha(changes[name])
        changed.add(name)
    return len(changed)

def transfer(old,out,source):
    from restore import verify,load
    import sys
    sys.path.insert(0,str(HERE.parent))
    from timeline.verify_source import PROJECT
    release=load((HERE.parent/"sources.json").read_bytes())["entries"][ID]
    raw=(old/"upstream.json").read_bytes()
    sig=(old/"upstream.sig").read_bytes()
    verify(release,raw,sig)
    changes,receipt=build(old,(HERE/"director.ts").read_bytes(),read_combat(source,release,raw))
    check(receipt["source"]==release and receipt["manifest"]==sha(raw),"source drift")
    check(not out.exists() and not out.resolve().is_relative_to(old.resolve()),"require a new independent batch")
    destination=out/"projects"/ID
    out.mkdir(parents=True,exist_ok=False)
    store=out/"store"
    store.mkdir()
    count=canonical_motion(old,changes,receipt,store)
    check(pin(receipt["files"])==PROJECT,"new pin differs")
    blocks=set()
    for name,digest in receipt["files"].items():
        if name in changes:
            data=changes[name]
        else:
            path=old/"projects"/ID/name
            validate_local(path)
            data=path.read_bytes()
        check(sha(data)==digest,name)
        target=destination/name
        target.parent.mkdir(exist_ok=True,parents=True)
        target.write_bytes(data)
    for key,name in json.loads(changes["mod.json"])["resources"].items():
        if key.startswith("stream/"):blocks.update(json.loads((destination/name).read_bytes())["chunks"])
    check(len(blocks)==receipt["blocks"],"block set differs")
    for digest in sorted(blocks):
        if (store/digest).exists():
            check(sha((store/digest).read_bytes())==digest,"corrupt converted block")
            continue
        path=old/"store"/digest
        validate_local(path)
        data=path.read_bytes()
        check(sha(data)==digest,"corrupt block: "+digest)
        (store/digest).write_bytes(data)
    (out/"upstream.json").write_bytes(raw)
    (out/"upstream.sig").write_bytes(sig)
    (out/"timeline.json").write_bytes(encode(receipt))
    print("Verified blocks:",len(blocks),"canonical motions:",count,"project:",PROJECT)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--previous",type=Path,required=True)
    p.add_argument("--source",type=Path,required=True,help="authorized local manifest, mod.sig and gamedata/database/Pal4db.db")
    p.add_argument("--out",type=Path,required=True)
    a=p.parse_args()
    transfer(a.previous.resolve(),a.out.absolute(),a.source.absolute())
