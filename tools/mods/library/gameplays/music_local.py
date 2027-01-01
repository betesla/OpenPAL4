"""Offline, fail-closed importer of authorized local PAL4Mods track packages.
No downloader, archive extraction to member paths, signer or player invocation.
"""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import sys
import tempfile
import zipfile
from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric import ec, utils
from cryptography.hazmat.primitives.hashes import SHA256

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parents[1]))
from streams import checked, split

MERGED="dbqw.bgm_merged"
FOLLOW={
    "dbqw.bgm_221_231":("ymlx_v221","ymlx_v221hq","ymlx_v231"),
    "dbqw.bgm_24_25":("ymlx_v24r","ymlx_v24o","ymlx_v24fix","ymlx_v25","ymlx_v25o","ymlx_v25s","fusion_v25"),
    "dbqw.bgm_27":("ymlx_v27","ymlx_v27o","ymlx_v27s"),
}
LIMIT=64<<20
KEY="d97f6c39e79fd2cf80a9b213b63319adab595dc092b5553a658fd2cd0b37f25c7bb87dfe2e470170dce7b8a52d3ab90cdbde6658b1c1cd0d10f65e1adbebfb7f"


def need(ok,why):
    if not ok:raise ValueError(why)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def parse(raw):
    def unique(pairs):
        result={}
        for k,v in pairs:
            need(k not in result,"duplicate JSON field")
            result[k]=v
        return result
    def reject(_):
        raise ValueError("nonfinite JSON constant")
    data=json.loads(raw.decode("utf-8"),object_pairs_hook=unique,parse_constant=reject)
    need(isinstance(data,dict),"expected a JSON object")
    return data


def catalog():
    db=parse((HERE/"sources.json").read_bytes())
    need(db["publicKey"]==KEY,"unexpected publisher")
    rows=db["entries"]+parse((HERE/"extra_sources.json").read_bytes())["entries"]
    index={r["id"]:r for r in rows}
    need(len(index)==len(rows),"duplicate source id")
    releases={k:r for k,r in index.items() if r.get("kind")=="music-excluded"}
    need(set(releases)==set(FOLLOW)|{MERGED},"recheck pinned music catalog")
    return releases,index


def local(path):
    need(path.is_absolute() and not str(path).startswith(("//","\\\\")) and
         ".." not in path.parts and ":" not in str(path)[len(path.drive):],
         "only absolute local paths without traversal or alternate streams")
    if os.name=="nt":
        import ctypes
        need(ctypes.windll.kernel32.GetDriveTypeW(str(path.anchor)) in (2,3,6),"not a local drive")
    return path


def read(path,limit):
    need(checked(local(path)).st_size<=limit,"metadata exceeds limit")
    return path.read_bytes()


def authenticate(data,sig):
    need(len(sig)==64,"expected 64-byte P-256 signature")
    key=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b"\x04"+bytes.fromhex(KEY))
    try:
        key.verify(utils.encode_dss_signature(int.from_bytes(sig[:32],"big"),int.from_bytes(sig[32:],"big")),
                   data,ec.ECDSA(SHA256()))
    except InvalidSignature:
        raise ValueError("untrusted signature") from None
    return parse(data)


def feed_record(row,data,sig):
    feed=authenticate(data,sig)
    need(type(feed["schema"]) is int and feed["schema"]==1 and feed["public_key"]==KEY and
         all(feed[k]==row[k] for k in ("id","version","size","name","homepage")) and
         type(feed["size"]) is int and 0<feed["size"]<=512<<20 and
         re.fullmatch("[0-9a-f]{64}",feed["sha256"]),"catalog/feed mismatch")
    need(feed["url"]==row["homepage"]+"/-/git/raw/main/packages/"+row["id"]+"-"+row["version"]+".p4mod.zip",
         "unknown release locator")
    return feed


def inventory(z,row,feed):
    infos=z.infolist()
    need(3<=len(infos)<=4096 and sum(i.file_size for i in infos)<=512<<20,"archive budget")
    seen=set()
    for i in infos:
        name=i.filename
        need(i.orig_filename==name and not i.is_dir() and not i.flag_bits&1 and
             i.compress_type in (zipfile.ZIP_STORED,zipfile.ZIP_DEFLATED) and
             stat.S_IFMT(i.external_attr>>16) in (0,stat.S_IFREG) and
             not any(c in name for c in ("\\",":")) and len(name)<=240 and
             all(p and p not in (".","..") and p==p.strip() and not p.endswith(".") for p in name.split("/"))
             and name.casefold() not in seen,"ambiguous, linked, encrypted or unsupported archive entry")
        seen.add(name.casefold())
    need(z.getinfo("mod.json").file_size<=1<<20 and z.getinfo("mod.sig").file_size==64,"manifest size")
    raw=z.read("mod.json")
    m=authenticate(raw,z.read("mod.sig"))
    need(type(m["schema"]) is int and m["schema"]==1 and m["kind"]=="content" and
         m["update_url"]==row["update_url"] and
         all(m[k]==feed[k] for k in ("id","name","version","author","public_key","homepage","description"))
         and all(isinstance(m[k],str) and m[k].strip() for k in ("author","description")),
         "manifest identity mismatch")
    need(isinstance(m["files"],list) and len(m["files"])+2==len(infos),"missing or unsigned member")
    names={"mod.json","mod.sig"}
    for f in m["files"]:
        path=f["path"]
        need(set(f)=={"path","size","sha256"} and path not in names and
             type(f["size"]) is int and 0<f["size"]==z.getinfo(path).file_size and
             re.fullmatch("[a-f0-9]{64}",f["sha256"]),"invalid signed member")
        names.add(path)
    need(names==set(z.namelist()),"archive inventory mismatch")
    return m,sha(raw)


def layout(m):
    known={"schema","kind","id","version","name","author","description","homepage","update_url","public_key",
           "default_enabled","supports","files","conflicts"}
    need(set(m)<=known and m.get("supports") in (["pal4_rw_11"],["*"]) and
         m.get("default_enabled",False) is False,"unrecognized signed behavior; inspect metadata")
    conflicts=m.get("conflicts",[])
    need(type(conflicts) is list and all(isinstance(i,str) and re.fullmatch("[a-z][a-z0-9_.-]{0,95}",i)
         and ".." not in i and i!=m["id"] for i in conflicts),"unsupported conflict declaration")
    need(0<len(m["files"])<=4093,"VK package entry budget")
    result={}
    for f in m["files"]:
        path=f["path"]
        need(path.isascii(),"nonportable source path")
        matched=re.fullmatch(r"gamedata/(?:palmusic|music)/([a-z0-9_-][a-z0-9_.-]{0,95}\.mp3)",path.lower())
        need(matched and f["size"]<=LIMIT,"expected flat MP3 tracks only; no archive or variant guessing")
        name=matched[1]
        need(not re.fullmatch(r"con|prn|aux|nul|com[0-9]|lpt[0-9]",name.split(".")[0]) and
             name not in result,"reserved name or conflicting stream")
        result[name]=f
    return result


def check_track(file):
    # Strict container subset, no codec, samples or external metadata lookup.
    # ISO Layer III frame boundaries only; does not assert decoder compatibility.
    size=file.stat().st_size
    with file.open("rb") as src:
        start=0
        header=src.read(10)
        if header.startswith(b"ID3"):
            need(len(header)==10 and header[3] in (2,3,4) and max(header[6:10])<128,
                 "unsupported ID3 header")
            start=10+(header[6]<<21)+(header[7]<<14)+(header[8]<<7)+header[9]
            if header[3]==4 and header[5]&16:start+=10
        if size>=128:
            src.seek(size-128)
            if src.read(3)==b"TAG":size-=128
        frames=0
        identity=None
        while start<size:
            src.seek(start)
            data=src.read(4)
            need(len(data)==4 and data[0]==255 and data[1]&0xe6==0xe2,"expected MPEG Layer III")
            version=(data[1]>>3)&3
            frequency=(data[2]>>2)&3
            index=data[2]>>4
            need(version!=1 and frequency!=3 and 0<index<15 and (data[3]&3)!=2,
                 "unsupported audio frame")
            if identity is None:identity=(version,frequency)
            need((version,frequency)==identity,"inconsistent stream format")
            rate=(44100,48000,32000)[frequency]//{3:1,2:2,0:4}[version]
            rates=((32,40,48,56,64,80,96,112,128,160,192,224,256,320) if version==3
                   else (8,16,24,32,40,48,56,64,80,96,112,128,144,160))
            start+=(144000 if version==3 else 72000)*rates[index-1]//rate+((data[2]>>1)&1)
            frames+=1
        need(frames>=3 and start==size,"incomplete or unknown audio structure")


def copy_verified(z,member,dest=None):
    h=hashlib.sha256()
    left=member["size"]
    with z.open(member["path"]) as source:
        while left:
            block=source.read(min(1<<20,left))
            need(block,"truncated member")
            h.update(block)
            if dest is not None:dest.write(block)
            left-=len(block)
        need(not source.read(1) and h.hexdigest()==member["sha256"],"signed member SHA-256 mismatch")


def policy(owner,binding,index,conflicts):
    req={"capabilities":["vk.resource.overlay@1"]}
    if owner==MERGED:
        need(not binding,"the merged edition is fixed, not a follow package")
        return req,sorted(set(conflicts)|set(FOLLOW))
    need(binding in {"dbqw."+i for i in FOLLOW[owner]} and binding not in conflicts and binding in index,
         "select exactly one compatible gameplay with --bind; automatic variant selection is not assumed")
    req["packages"]={binding:index[binding]["version"]}
    return req,sorted(set(conflicts)|{MERGED})


def save(path,value):
    path.write_text(json.dumps(value,ensure_ascii=False,indent=2)+"\n","utf8")


def stage(z,tracks,work,project):
    rows=[]
    resources={}
    chunks={}
    for i,(name,f) in enumerate(sorted(tracks.items())):
        key="stream/palmusic/"+name
        member=f"content/track{i:04d}.json"
        temp=work/"input.mp3"
        with temp.open("xb") as dest:copy_verified(z,f,dest)
        check_track(temp)
        descriptor=project/member
        split(temp,descriptor,work/"store")
        temp.unlink()
        spec=parse(descriptor.read_bytes())
        h=hashlib.sha256()
        for block in spec["chunks"]:
            data=(work/"store"/block).read_bytes()
            need(sha(data)==block,"bad store digest")
            h.update(data)
            chunks[block]=len(data)
        need(h.hexdigest()==f["sha256"] and spec["size"]==f["size"],"track did not round-trip")
        resources[key]=member
        rows.append(dict(f,resource=key))
    save(work/"blocks.json",chunks)
    return rows,resources


def execute(a):
    releases,index=catalog()
    row=releases[a.id]
    data=read(a.feed,1<<20)
    feed=feed_record(row,data,read(a.signature,64))
    need(checked(local(a.package)).st_size==row["size"],"wrong archive size")
    with a.package.open("rb") as source:
        need(hashlib.file_digest(source,"sha256").hexdigest()==feed["sha256"],"wrong archive digest")
        source.seek(0)
        with zipfile.ZipFile(source) as z:
            m,manifest_digest=inventory(z,row,feed)
            if a.inspect:
                for f in m["files"]:copy_verified(z,f)
                print(json.dumps(dict(id=m["id"],verifiedSource=True,converted=False,fields=sorted(m),
                         members=len(m["files"]),suffixes=dict(Counter(Path(f["path"]).suffix for f in m["files"])),
                         paths=[f["path"] for f in m["files"][:12]]),ensure_ascii=True))
                return
            tracks=layout(m)
            requires,conflicts=policy(a.id,a.bind,index,m.get("conflicts",[]))
            out=local(a.output)
            checked(out.parent,directory=True)
            need(not os.path.lexists(out) and not out.resolve().is_relative_to(HERE.parents[3]),
                 "new private output outside the repository required")
            origin=dict(id=a.id,name=row["name"],version=row["version"],author=row["author"],signedAuthor=m["author"],
                        sha256=feed["sha256"],sourceKey=KEY,url=row["update_url"],homepage=row["homepage"],
                        feedSha256=sha(data),manifestSha256=manifest_digest)
            with tempfile.TemporaryDirectory(dir=out.parent,prefix=".music-") as tmp:
                work=Path(tmp)/"stage"
                project=work/"projects"/a.id
                project.mkdir(parents=True)
                rows,resources=stage(z,tracks,work,project)
                save(project/"mod.json",dict(format=1,role="extension",hostApi="^1.0.0",id=a.id,
                    name=row["name"],version=row["version"],author=row["author"],origin=origin,
                    description=m["description"],requires=requires,conflicts=conflicts,resources=resources))
                save(work/"sources.json",dict(entries=[dict(origin,project="projects/"+a.id,
                     assets=rows,boundTo=a.bind,description=m["description"],localOnly=True)]))
                source.seek(0)
                need(hashlib.file_digest(source,"sha256").hexdigest()==feed["sha256"],"package changed")
                need(not os.path.lexists(out),"output already exists")
                work.rename(out)
            print(json.dumps(dict(id=a.id,tracks=len(rows),signedVK=False,localOnly=True)))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--id",required=True,choices=[*FOLLOW,MERGED])
    for option in ("package","feed","signature"):
        p.add_argument("--"+option,required=True,type=Path)
    p.add_argument("--bind")
    group=p.add_mutually_exclusive_group(required=True)
    group.add_argument("--inspect",action="store_true")
    group.add_argument("--output",type=Path)
    try:execute(p.parse_args())
    except (ValueError,OSError,KeyError,TypeError,zipfile.BadZipFile,RuntimeError,EOFError) as exc:
        p.exit(2,"Rejected: "+str(exc)+"\n")


if __name__=="__main__":
    main()
