"""Stage only individually signed, non-audio gameplay members. No archive download."""
import argparse
import collections
import concurrent.futures
import functools
import json
from pathlib import Path
import re
import sys
import threading
import time
import urllib.parse

sys.path.insert(0,str(Path(__file__).resolve().parent.parent))
import extra_fetch as ef
from upstream import check,sha,HERE

RELEASES={r["id"]:r for r in ef.RELEASES if r["kind"] in ("archive","inherits")}
GRAPHICS={"effect":{".eft",".hef",".dds",".dff",".png"},
          "palweapon":{".dff",".eff",".scl",".png",".dds"},
          "palactor":{".tab",".anm",".amf",".amd",".dff",".dds",".png"},
          "editdata":{".evf",".cam",".npc",".pwy",".mst",".df",".def",".gob",".png",".dff"}}
local=threading.local()


def options():
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ("cache","stock","workspace"):
        p.add_argument("--"+arg,type=Path,required=True)
    p.add_argument("ids",nargs="+",choices=list(RELEASES))
    return p


def details(rec):
    name=rec["path"]
    check(re.fullmatch("[0-9a-f]{64}",rec["sha256"]) and name.startswith("gamedata/") and
          "\\" not in name and ":" not in name and not any(x in ("",".","..") for x in name.split("/")),"invalid member")
    _,group,key=name.split("/",2)
    group=group.lower()
    if group=="editdata" and key.lower().startswith("scene/"):key=key[6:]
    return group,key.lower()


def eligible(rec):
    group,key=details(rec)
    suffix=Path(key).suffix
    return (suffix in GRAPHICS.get(group,set()) and
            (group!="editdata" or rec["path"].lower().startswith("gamedata/editdata/scene/")) and
            not any(tag in key for tag in ("music","原版","副本","备份","bgm")) and
            0<rec["size"]<=((64 if group=="palactor" and suffix==".dff" else 32)<<20))


@functools.lru_cache(maxsize=8192)
def file_hash(path):
    return sha(path.read_bytes()) if path.is_file() else None


def stock_hash(args,group,key):
    root=args.workspace/"PALActor" if group=="palactor" else args.stock/("scenedata" if group=="editdata" else group)
    return file_hash(root/key)


def collect(args):
    pending={}
    for key in args.ids:
        r=RELEASES[key]
        if r["kind"]!="archive":continue
        inv=ef.tagged_manifest(args.cache,r,True)
        for rec in inv["files"]:
            if not eligible(rec) or rec["sha256"] in pending:continue
            group,path=details(rec)
            if stock_hash(args,group,path)==rec["sha256"]:continue
            pending[rec["sha256"]]=(r,rec)
    return pending


def acquire(args,r,rec):
    import requests
    check(eligible(rec),"not approved graphics/scene data")
    target=args.workspace/"cache"/rec["sha256"]
    if target.exists():
        ef.checked(rec,target.read_bytes())
        return
    if not hasattr(local,"http"):local.http=requests.Session()
    url=ef.tag_base(r)+urllib.parse.quote(rec["path"])
    for attempt in range(3):
        try:
            with local.http.get(url,timeout=22,stream=True) as response:
                response.raise_for_status()
                data=response.raw.read(rec["size"]+1,decode_content=True)
            ef.checked(rec,data)
            target.write_bytes(data)
            return
        except (OSError,ValueError,requests.RequestException):
            if attempt==2:raise
            time.sleep(2**attempt)


def main():
    p=options()
    p.add_argument("--fetch",action="store_true")
    args=p.parse_args()
    check(not args.workspace.resolve().is_relative_to(HERE.parents[3]),"private workspace only")
    (args.workspace/"cache").mkdir(parents=True,exist_ok=True)
    pending=collect(args)
    size=sum(rec["size"] for r,rec in pending.values())
    print(len(pending),size,flush=True)
    check(size<=1024<<20,"batch budget exceeded")
    if not args.fetch:return
    failed=[]
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        jobs={pool.submit(acquire,args,r,rec):rec for r,rec in pending.values()}
        for i,job in enumerate(concurrent.futures.as_completed(jobs),1):
            try:job.result()
            except Exception as exc:
                failed.append([jobs[job]["path"],str(exc)[:200]])
                if len(failed)<=3:print(failed[-1],flush=True)
            if i%50==0:print(i,"failed",len(failed),flush=True)
    print(len(pending),"complete, failures",len(failed))
    if failed:raise ValueError(failed[:8])


if __name__=="__main__":
    main()
