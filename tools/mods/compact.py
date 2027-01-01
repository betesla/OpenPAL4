"""Coalesce one author's resource-only work before signing, without touching the input projects."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import zlib
from tempfile import TemporaryDirectory

HERE=Path(__file__).resolve().parent
LIMIT=64 << 20


def require(cond, message):
    if not cond:
        raise ValueError(message)


def read(path):
    return json.loads(path.read_bytes())


def write(path,value):
    path.write_text(json.dumps(value,sort_keys=True,ensure_ascii=False,indent=2)+"\n",encoding="utf8")


def project_bytes(root,member):
    require(member.startswith("content/") and re.fullmatch(r"[a-zA-Z0-9_./-]+",member)
            and all(p not in ("",".","..") for p in member.split("/")), "invalid project path")
    file=root/member
    require(file.resolve().is_relative_to(root.resolve()) and file.is_file()
            and file.stat().st_size<=LIMIT,"invalid member")
    return file.read_bytes()


def merge(inputs,package,dest):
    require(re.fullmatch(r"[a-z][a-z0-9._-]{0,95}",package) and ".." not in package
            and not package.endswith("."),"invalid output ID")
    resources,blobs,members={}, {}, set()
    common=None
    before=0
    for root in inputs:
        doc=read(root/"mod.json")
        require(set(doc)=={"format","role","version","hostApi","work","id","resources"}
                and doc["format"]==1 and doc["role"]=="extension",
                "only plain resource shards without code, dependencies or settings can be consolidated")
        name=doc.pop("id")
        files=doc.pop("resources")
        require(name not in members and name!=package and files,"duplicate ID or empty shard")
        members.add(name)
        if common is None:
            common=doc
        require(common==doc,"mismatched work or release")
        loaded={}
        for key,member in files.items():
            # Changing the owner of namespaced VFS, scenes or story is not a
            # storage optimization. Keep these as their own signed projects.
            require(key.startswith("actors/") and key not in resources,"nonportable or duplicate key: "+key)
            if member not in loaded:
                data=project_bytes(root,member)
                before+=len(data)
                require(data[:4]==b"P4Z1" and 8<len(data) and 0<int.from_bytes(data[4:8],"little")<=32<<20,
                        "expected a bounded actor payload")
                unpack=zlib.decompressobj()
                size=int.from_bytes(data[4:8],"little")
                raw=unpack.decompress(data[8:],size+1)
                require(len(raw)==size and unpack.eof and not unpack.unused_data,"corrupt actor payload")
                path="content/"+hashlib.sha256(raw).hexdigest()+".p4z"
                if path not in blobs or len(data)<len(blobs[path]):
                    blobs[path]=data
                loaded[member]=path
            resources[key]=loaded[member]
    declared=common["work"]["members"] if common else []
    require(isinstance(declared,list) and declared and len(declared)==len(members)
            and set(declared)==members,"missing or duplicate work members")
    require(sum(map(len,blobs.values()))<LIMIT,"keep the original work split: unique data exceeds budget")
    common["work"]["members"]=[package]
    common.update(id=package,resources=resources)
    (dest/"content").mkdir(parents=True)
    for key,value in blobs.items():
        (dest/key).write_bytes(value)
    write(dest/"mod.json",common)
    return dict(id=package,resourceCount=len(resources),uniqueFiles=len(blobs),sourceBytes=before,
                uniqueBytes=sum(map(len,blobs.values())),sourceMembers=sorted(members))


def build(a):
    require(not a.out.exists(),"use an unused output directory")
    a.out.parent.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory(dir=a.out.parent) as tmp:
        root=Path(tmp)
        report=merge(a.projects,a.package,root/"project")
        library=root/"library"
        library.mkdir()
        archive=library/(a.package+".p4mod")
        subprocess.run([sys.executable,"-B",HERE/"build.py",root/"project",archive,
                        "--host",a.host,"--key",a.key],check=True)
        base="pal4.base"
        shutil.copyfile(a.base/"library"/(base+".p4mod"),library/(base+".p4mod"))
        trust=root/"trust.json"
        write(trust,{base:read(a.base/"trust.json")[base],a.package:a.public})
        profile=root/"profile.json"
        write(profile,dict(base=base,enabled=[a.package]))
        plan=json.loads(subprocess.check_output([a.host,"plan",library,trust,profile]))["data"]
        require({k for k,v in plan["lock"]["resources"].items() if v==a.package}==
                set(read(root/"project/mod.json")["resources"]),"resource mapping changed")
        report.update(signedBytes=archive.stat().st_size,lock=plan["lockSha256"],
                      digest=plan["lock"]["packages"][a.package]["digest"])
        write(root/"profile.lock",plan["lock"])
        write(root/"report.json",report)
        root.rename(a.out)
        print(json.dumps(report))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("key","host","base","out"):
        p.add_argument("--"+key,type=Path,required=True)
    for key in ("public","package"):
        p.add_argument("--"+key,required=True)
    p.add_argument("projects",type=Path,nargs="+")
    build(p.parse_args())
