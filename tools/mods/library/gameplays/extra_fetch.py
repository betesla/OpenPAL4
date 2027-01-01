"""Fetch only pinned graphics/database projects. Never fetch music or execute a mod."""
from pathlib import Path
import argparse
import hashlib
import json
import urllib.parse
import urllib.request
import zipfile
from upstream import HERE, check, sha, fetch, ec, utils, SHA256

RELEASES=json.loads((HERE/"extra_sources.json").read_bytes())["entries"]
SMALL={"assets","inherits"}
SIGNED={"archive",*SMALL}
ASSETS={"png","dds","db","dff","eft","hef","eff","scl"}


def signed(row,data,sig):
    check(sha(data)==row["manifestSha256"] and len(sig)==64,"bad signature metadata")
    signer=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b"\x04"+bytes.fromhex(row["public_key"]))
    signer.verify(utils.encode_dss_signature(int.from_bytes(sig[:32],"big"),int.from_bytes(sig[32:],"big")),
                  data,ec.ECDSA(SHA256()))
    manifest=json.loads(data)
    check(manifest["id"]==row["id"] and manifest["version"]==row["version"] and
          manifest["public_key"]==row["public_key"] and manifest["author"]==row["signedAuthor"],"wrong identity")
    files=manifest["files"]
    check(len(files)==row["members"]==len(set(x["path"] for x in files)),"invalid file inventory")
    return manifest


def checked(record,blob):
    check(len(blob)==record["size"] and sha(blob)==record["sha256"],"wrong content: "+record["path"])
    return blob


def archive(cache,row,offline):
    check(row["kind"] in SMALL and row["size"]<=50000000,"not an approved graphics/DB package")
    file=cache/(row["id"]+".zip")
    if not file.exists() and not offline:
        data=fetch(row["url"],row["size"])
        check(sha(data)==row["sha256"],"source zip drift")
        file.write_bytes(data)
    with file.open("rb") as stream:
        check(hashlib.file_digest(stream,"sha256").hexdigest()==row["sha256"],"cache mismatch")
    with zipfile.ZipFile(file) as z:
        m=signed(row,z.read("mod.json"),z.read("mod.sig"))
        check(len(z.infolist())==2+len(m["files"]),"unsigned zip member")
        for x in m["files"]:
            path=x["path"]
            check(path.split(".")[-1].lower() in ASSETS and x["size"]==z.getinfo(path).file_size<=16000000,"unexpected payload")
        return m,{x["path"]:checked(x,z.read(x["path"])) for x in m["files"]}


def tag_base(row):
    check(row["kind"]=="archive" and "/archive/" in row["url"],"invalid source kind")
    return row["url"].replace("/archive/","/raw/")[:-4]+"/"


def tagged_manifest(cache,row,offline):
    url=tag_base(row)
    def source(name,limit):
        file=cache/(row["id"]+"."+name)
        if not file.exists() and not offline:file.write_bytes(fetch(url+name,limit))
        return file.read_bytes()
    return signed(row,source("mod.json",8<<20),source("mod.sig",64))


def tagged_source(cache,row,record,offline):
    name=record["path"]
    check(name.startswith("gamedata/") and not any(p in {"",".",".."} for p in name.split("/"))
          and name.split(".")[-1].lower() in ASSETS|{"cs","csb","info","mst","npc","pwy","tab","anm","amf","amd","cam","gob","df","evf","def"}
          and not "music" in name.lower() and record["size"]<=32<<20,"member not eligible")
    file=cache/record["sha256"]
    if not file.exists() and not offline:
        blob=fetch(tag_base(row)+urllib.parse.quote(name),record["size"])
        file.write_bytes(checked(record,blob))
    return checked(record,file.read_bytes())


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cache",type=Path,required=True)
    p.add_argument("--offline",action="store_true")
    a=p.parse_args()
    a.cache.mkdir(exist_ok=True,parents=True)
    for row in RELEASES:
        if row["kind"] in SMALL:
            manifest,_=archive(a.cache,row,a.offline)
            del _
        elif row["kind"]=="archive":
            manifest=tagged_manifest(a.cache,row,a.offline)
            for record in manifest["files"]:
                if record["path"].lower().startswith("gamedata/database/"):
                    tagged_source(a.cache,row,record,a.offline)
        else:continue
        print(row["id"],len(manifest["files"]),flush=True)
