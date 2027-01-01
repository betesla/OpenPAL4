"""Pin and authenticate the standalone, database-only PAL4Mods gameplay releases."""
from pathlib import Path
import argparse
import hashlib
import io
import json
import time
import urllib.request
import zipfile
from cryptography.hazmat.primitives.asymmetric import ec, utils
from cryptography.hazmat.primitives.hashes import SHA256

HERE=Path(__file__).resolve().parent
ORIGIN="https://cnb.cool/pal4_inject/pal4-gaonan/-/git/raw/main/"
KEY="d97f6c39e79fd2cf80a9b213b63319adab595dc092b5553a658fd2cd0b37f25c7bb87dfe2e470170dce7b8a52d3ab90cdbde6658b1c1cd0d10f65e1adbebfb7f"
RELEASES="""diffopt_v10 lxfx_hard_v34 lxfx_normal_v34 magic_v231 magicfix_v24 menghua_v11 mushen_v24 mutant_v24
ymlx_fun ymlx_v20 ymlx_v21 ymlx_v22h ymlx_v22s ymlx_v23 ymlx_v231 ymlx_v24fix ymlx_v24o ymlx_v24r ymlx_v24s
youai_v101 zxy_v20 mg_v27""".split()
FILES=("Pal4db.db","shopdb.db","combatDb.db")


def check(ok,message):
    if not ok:raise ValueError(message)


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def fetch(url,limit):
    for n in range(3):
        try:
            with urllib.request.urlopen(url,timeout=18) as f:
                data=f.read(limit+1)
                check(len(data)<=limit,"excessive download")
                return data
        except OSError:
            if n==2:raise
            time.sleep(1)


def verify(release,blob):
    check(len(blob)==release["size"] and sha(blob)==release["sha256"],"zip mismatch")
    with zipfile.ZipFile(io.BytesIO(blob)) as z:
        check(len(z.infolist())==len(set(z.namelist())) and all(x.file_size<=3<<20 for x in z.infolist()),"zip structure")
        data=z.read("mod.json")
        sig=z.read("mod.sig")
        check(len(sig)==64,"signature length")
        signer=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b"\x04"+bytes.fromhex(KEY))
        signer.verify(utils.encode_dss_signature(int.from_bytes(sig[:32],"big"),int.from_bytes(sig[32:],"big")),
                      data,ec.ECDSA(SHA256()))
        m=json.loads(data)
        check(m["public_key"]==KEY and all(m[k]==release[k] for k in ("id","version","name"))
              and m["author"]==release["signedAuthor"],"identity")
        expected={"gamedata/database/"+k.lower():k for k in FILES}
        check(set(z.namelist())=={"mod.json","mod.sig",*(r["path"] for r in m["files"])},"unsigned file")
        records={}
        for r in m["files"]:
            name=expected[r["path"].lower()]
            content=z.read(r["path"])
            check(name not in records and len(content)==r["size"] and sha(content)==r["sha256"],"member mismatch")
            records[name]=content
        check(set(records)==set(FILES),"not a three-member pack")
        return m,records


def obtain(cache,release,offline=False):
    root=release["id"]+"-"+release["version"]+".p4mod.zip"
    check(release["id"] in {"dbqw."+n for n in RELEASES} and release["url"]==ORIGIN+"packages/"+root
          and 0<release["size"]<350000 and "/" not in root and "\\" not in root,"not an approved gameplay release")
    dest=cache/root
    if not dest.exists() and not offline:
        data=fetch(release["url"],release["size"])
        verify(release,data)
        dest.write_bytes(data)
    return verify(release,dest.read_bytes())


def refresh(catalog,cache):
    cache.mkdir(exist_ok=True,parents=True)
    source={x["id"]:x for x in json.loads(catalog.read_bytes())["entries"]}
    pinned=[]
    for suffix in RELEASES:
        mid="dbqw."+suffix
        entry=source[mid]
        url=ORIGIN+"feeds/"+mid+"/update.json"
        check(entry["update_url"]==url,"wrong source")
        release=json.loads(fetch(url,32768))
        check(release["public_key"]==KEY and all(release[k]==entry[k] for k in ("id","name","version","size")),mid+" feed drift")
        selected={k:release[k] for k in ("id","version","name","author","size","url","sha256","homepage")}
        selected["update_url"]=url
        selected["signedAuthor"]=release["author"]
        selected["author"]=entry["author"]
        manifest,_=obtain(cache,selected)
        selected["files"]=manifest["files"]
        pinned.append(selected)
        print(mid,"verified",flush=True)
    print("verified",len(pinned))
    return dict(catalogSha256=sha(catalog.read_bytes()),publicKey=KEY,entries=pinned)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--catalog",required=True,type=Path)
    p.add_argument("--cache",required=True,type=Path)
    p.add_argument("--out",required=True,type=Path)
    args=p.parse_args()
    args.out.write_text(json.dumps(refresh(args.catalog,args.cache),ensure_ascii=False,indent=2)+"\n","utf8")
