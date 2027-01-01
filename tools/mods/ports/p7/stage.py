"""Move a private legacy catalog's playtest seeds into the signing owner's packages.

Inputs must already be trusted by the developer and signed by the supplied author.
No game source assets or keys are written into the checkout. The launcher receives
only the package directory and a generic package index, never a slot list.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from build import archive, sign


def read(path):
    return json.loads(path.read_bytes())


def write(path,value):
    path.write_text(json.dumps(value,ensure_ascii=False,separators=(",",":")),encoding="utf8")


def members(data):
    # The native reader has already checked signature, paths and member bounds.
    files={}
    count,=struct.unpack_from("<I",data,8)
    pos=12
    for _ in range(count):
        n,size=struct.unpack_from("<II",data,pos)
        pos+=8
        name=data[pos:pos+n].decode("ascii")
        pos+=n
        files[name]=data[pos:pos+size]
        pos+=size
    if pos != len(data)-64 or count!=len(files):raise ValueError("Invalid member table")
    return files


def attach(data, entries, key, pin=False):
    files=members(data)
    manifest=json.loads(files["mod.json"])
    for descriptor,seed,image in entries:
        manifest.setdefault("trials",[]).append(descriptor)
        for field,payload in (("save",seed),("preview",image)):
            if payload is not None:
                member=descriptor[field]
                if member in files:raise ValueError("Trial member collision: "+member)
                files[member]=payload
    if pin:
        from capability_hints import infer, declare
        declare(manifest, infer(manifest,files))
    files["mod.json"]=json.dumps(manifest,ensure_ascii=False,separators=(",",":")).encode()
    return archive(files,key)


def stage(a):
    def run(*args):
        proc=subprocess.run([a.host,*args],capture_output=True)
        if proc.returncode:raise ValueError((proc.stderr or proc.stdout)[:512])
        return json.loads(proc.stdout)["data"]
    index=read(a.legacy/"index.json")
    trials=index.pop("trials")
    if not trials:raise ValueError("No legacy trials")
    grouped={}
    for item in trials:
        slot=int(item["slot"])
        if not 0<=slot<=99:raise ValueError("Invalid legacy slot")
        name="entry-"+str(slot)
        desc=dict(id=name,name=item["title"],save=f"content/trials/{name}.dat")
        if item.get("hint"):desc["instructions"]=item["hint"]
        image=None
        if item.get("preview"):
            png=(a.legacy/item["preview"]).resolve(strict=True)
            if png.parent!=a.legacy or png.suffix!=".png":raise ValueError(png)
            image=png.read_bytes()
            desc["preview"]=f"content/trials/{name}.png"
        seed=(a.legacy/f"{slot}.dat").resolve(strict=True)
        if seed.parent!=a.legacy:raise ValueError(seed)
        grouped.setdefault(item["owner"],[]).append((desc,seed.read_bytes(),image))
    public=sign("public",a.key).decode().strip()
    trust=read(a.profile/"trust.json")
    out=a.out/"library"
    out.mkdir(parents=True)
    packages=a.assets/"packages"
    packages.mkdir(parents=True)
    for item in index["packages"]:
        owner=item["id"]
        if Path(owner).name!=owner or item["key"]!=trust[owner]:raise ValueError(owner)
        src=a.profile/"library"/(owner+".p4mod")
        data=src.read_bytes()
        verified=run("inspect",src,a.profile/"trust.json")
        if hashlib.sha256(data).hexdigest()!=verified["digest"] or verified["digest"]!=item["sha256"]:
            raise ValueError("Input changed")
        entries=grouped.pop(owner,[])
        pin=getattr(a,"declare",False) and owner!=index["base"]
        if entries or pin:
            if trust[owner]!=public:raise ValueError("Not signed by this author: "+owner)
            data=attach(data,entries,a.key,pin)
        item.pop("trial",None)
        item.update(size=len(data),sha256=hashlib.sha256(data).hexdigest())
        (out/src.name).write_bytes(data)
        (packages/src.name).write_bytes(data)
    if grouped:raise ValueError("Missing owners")
    write(a.out/"trust.json",trust)
    write(a.out/"profile.json",read(a.profile/"profile.json"))
    args=[out,a.out/"trust.json",a.out/"profile.json",a.out/"profile.lock"]
    receipt=run("apply",*args)
    write(a.out/"apply.json",receipt)
    rows=run("trial-list",*args)["trials"]
    if len(rows)!=len(trials):raise ValueError("Unexpected entry count")
    for i,row in enumerate(rows):
        dest=a.out/f"seed-{i}.dat"
        run("trial-extract",*args,row["package"],row["id"],dest)
        slot=int(row["id"].split("-")[-1])
        if dest.read_bytes()!=(a.legacy/f"{slot}.dat").read_bytes():raise ValueError("Seed mismatch")
    write(a.assets/"index.json",index)
    print("Signed trial entries",len(rows),receipt["lockSha256"])


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("host","legacy","profile","assets","out","key"):
        p.add_argument("--"+name,type=lambda x:Path(x).resolve(),required=True)
    p.add_argument("--declare",action="store_true",help="Pin inferred capability declarations on author-signed outputs")
    stage(p.parse_args())
