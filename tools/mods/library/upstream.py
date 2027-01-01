"""Capture the public PAL4Mods inventory. Only JSON and detached signatures, never binaries."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
from urllib.parse import urlsplit

from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils

REGISTRY = "https://gitee.com/betesla/pal4_inject/raw/mod-catalog/"
SOURCES = ("catalog-v3", "exp-author-catalog", "inherited-gameplays", "gameplay-dependencies",
           "gameplay-conflicts", "conflicts", "packs")
ID = re.compile(r"[a-z][a-z0-9_.-]{0,95}")

def require(ok, why):
    if not ok:
        raise ValueError(why)

def read(path):
    return json.loads(path.read_bytes())

def write(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf8")

def get(directory, name, url):
    path = directory / name
    u = urlsplit(url)
    require(u.scheme == "https" and not u.username and u.hostname in
            {"gitee.com", "cnb.cool", "cdn.anlan.store"}, "unexpected catalog host: " + url)
    if not path.exists():
        proc = subprocess.run(["curl.exe", "-fsSL", "--proto", "=https", "--max-time", "18", "--retry", "1",
                               "--connect-timeout", "6", "--max-filesize", "4194304", url], capture_output=True, timeout=50)
        if proc.returncode:
            raise RuntimeError(proc.stderr.decode("utf8","replace")[:200])
        if name.endswith(".json"):
            json.loads(proc.stdout)
        else:
            require(len(proc.stdout)==64, "not a P256 signature")
        path.write_bytes(proc.stdout)
    return path.read_bytes()

def verify(raw, sig, key):
    require(len(sig)==64 and len(key)==128,"invalid key or signature length")
    pub = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), b"\x04"+bytes.fromhex(key))
    der = utils.encode_dss_signature(int.from_bytes(sig[:32],"big"),int.from_bytes(sig[32:],"big"))
    pub.verify(der,raw,ec.ECDSA(hashes.SHA256()))

def capture(directory, output, retain_unavailable=False):
    directory.mkdir(exist_ok=True,parents=True)
    hashes_by_file = {}
    for name in SOURCES:
        file = "catalog.json" if name=="catalog-v3" else name+".json"
        hashes_by_file[file] = sha256(get(directory,file,REGISTRY+name+".json")).hexdigest()
    root = read(directory/"catalog.json")
    pending = {}
    def register(row, author):
        name = row["id"]
        require(ID.fullmatch(name) and ".." not in name and name not in pending, name)
        require(not author or name.startswith(tuple(author["prefixes"])), "prefix: "+name)
        pending[name]=(row,author)
    for row in root["entries"]:
        register(row,None)
    for author in root["authors"]:
        require(ID.fullmatch(author["id"]) and ".." not in author["id"], "bad author")
        name = "author-"+author["id"]+".json"
        raw = get(directory,name,author["catalog_url"])
        hashes_by_file[name] = sha256(raw).hexdigest()
        for row in json.loads(raw)["entries"]:
            register(row,author)
    def capture_one(name):
        row, author = pending[name]
        url = row["update_url"]
        key = (author or row)["public_key"]
        try:
            raw = get(directory,name+".feed.json",url)
            verify(raw,get(directory,name+".feed.sig",url+".sig"),key)
            feed = json.loads(raw)
            require(feed["schema"]==1 and feed["id"]==name and feed["public_key"]==key,"feed identity")
            require(re.fullmatch("[a-fA-F0-9]{64}",feed["sha256"]) and feed["size"]>0,"bad digest or size")
            entry = {k:feed[k] for k in ("name","version","author","size","sha256","description")}
            entry.update(publisher=author["id"] if author else row["author"],
                         publisherName=author["name"] if author else row["author"],
                         homepage=feed.get("homepage") or row.get("homepage") or (author or {}).get("homepage"),
                         feed=url, feedSha256=sha256(raw).hexdigest(),sourceKey=key)
            if row["version"]!=feed["version"] or row["size"]!=feed["size"]:
                entry.update(listedVersion=row["version"],listedSize=row["size"])
            print("verified",name,entry["version"],flush=True)
            return name,entry
        except Exception as err:
            print("ERROR",name,type(err).__name__,str(err)[:200],flush=True)
            if retain_unavailable and isinstance(err, RuntimeError):
                # Keep a visible inventory gap; never pass it to an artifact builder.
                return name,dict(unverified=True,feed=url,name=row["name"],version=row["version"],
                                 publisher=author["id"] if author else row["author"],
                                 author=author["name"] if author else row["author"],description=row["description"])
            return name,None
    with ThreadPoolExecutor(max_workers=3) as ex:
        inventory = dict(ex.map(capture_one,sorted(pending)))
    require(all(inventory.values()),"incomplete signed catalog; retry against same cache")
    gameplays={}
    for file in ("exp-author-catalog.json","inherited-gameplays.json"):
        for item in read(directory/file)["entries"]:
            gameplays.setdefault(item["id"],[]).append(dict(source=file,**item))
    result=dict(registry=REGISTRY+"catalog-v3.json",sources=hashes_by_file,entries=inventory,gameplays=gameplays)
    write(output,result)
    missing=[k for k,v in inventory.items() if v.get("unverified")]
    print(len(inventory)-len(missing),"signed works;",len(gameplays),"gameplay listings; unavailable:",missing)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("cache",type=Path,help="use a new directory for a live refresh")
    p.add_argument("output",type=Path)
    p.add_argument("--retain-unavailable",action="store_true",help="retain unreachable listings without declaring them verified")
    a=p.parse_args()
    capture(a.cache,a.output,a.retain_unavailable)
