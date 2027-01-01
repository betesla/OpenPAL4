"""Generate signed P10 incremental database profiles and require failed updates to preserve the lock."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

MODS=Path(__file__).resolve().parents[3]
CAP="vk.rules.database@1"
TUNE="example.dbtune"
REWARD="example.dbreward"
MORE="example.dbmore"
CONFLICT="example.dbconflict"
INVALID="example.dbinvalid"


def save(path,obj):
    path.write_text(json.dumps(obj,ensure_ascii=False,indent=2)+"\n","utf8")


def run(*cmd,error=None):
    p=subprocess.run(cmd,capture_output=True,timeout=120)
    try: data=json.loads(p.stdout)
    except ValueError: raise RuntimeError((p.stderr or p.stdout)[:1000]) from None
    if error:
        if not p.returncode or data.get("error",{}).get("code")!=error:
            raise RuntimeError(str(data)[:1000])
        return data["error"]
    if p.returncode or "data" not in data:raise RuntimeError(str(data)[:1000])
    return data["data"]


def monster(**fields):
    return dict(table="Monster",id=2501,set=fields)


def documents():
    return {
        TUNE:[monster(CA_MAX_HP=42,MA_NAME="P10 Scout")],
        REWARD:[monster(CA_EXPERIENCE=20)],
        MORE:[dict(table="Monster",id=2798,name="scout",clone=2501,set=dict(MA_NAME="P10 Twin")),
              dict(table="Prescription",id=8190,name="pattern",clone=8000,
                   set=dict(PRA_NAME="P10 Pattern",P_MAT_1={"$ref":MORE+":leaf"})),
              dict(table="Property",id=3290,name="leaf",clone=3000,set=dict(PA_NAME="P10 Leaf"))],
        CONFLICT:[monster(CA_MAX_HP=45)],
        INVALID:[monster(CA_SPEED="45")],
    }


def build(args):
    root=args.out.resolve()
    if root.is_relative_to(MODS.parents[1]):raise ValueError("use a new private output outside the repository")
    root.mkdir(parents=True,exist_ok=False)
    trust={"pal4.base":json.loads((args.base/"trust.json").read_bytes())["pal4.base"]}
    signed=root/"signed"
    signed.mkdir()
    shutil.copyfile(args.base/"library/pal4.base.p4mod",signed/"pal4.base.p4mod")
    for owner,edits in documents().items():
        src=root/"src"/owner
        (src/"content").mkdir(parents=True)
        save(src/"mod.json",dict(format=1,id=owner,role="extension",version="1.0.0",hostApi="^1.0.0",
            requires=dict(capabilities=[CAP]),resources={"rules/database/"+owner:"content/patch.json"}))
        save(src/"content/patch.json",dict(schema=1,edits=edits))
        trust[owner]=run(sys.executable,"-B",MODS/"build.py",src,signed/(owner+".p4mod"),
                         "--key",args.key,"--host",args.host)["publicKey"]
    for name,enabled in [("on",[TUNE,REWARD]),("off",[]),("clones",[TUNE,REWARD,MORE]),("health",[TUNE])]:
        folder=root/name
        lib=folder/"library"
        lib.mkdir(parents=True)
        owners=["pal4.base",*enabled]
        for owner in owners:shutil.copyfile(signed/(owner+".p4mod"),lib/(owner+".p4mod"))
        save(folder/"trust.json",{k:trust[k] for k in owners})
        save(folder/"profile.json",dict(base="pal4.base",enabled=enabled))
        command=(lib,folder/"trust.json",folder/"profile.json",folder/"profile.lock")
        active=run(args.host,"apply",*command)
        save(folder/"apply.json",active)
        if active["lockSha256"]!=run(args.host,"replay",*command)["lockSha256"]:raise RuntimeError("lock drift")
        print(name,active["lockSha256"])
    save(root/"trust.json",trust)
    prior=(root/"on/profile.lock").read_bytes()
    for owner,error in [(CONFLICT,"database.conflict"),(INVALID,"database.invalid")]:
        save(root/"negative.json",dict(base="pal4.base",enabled=[TUNE,REWARD,owner]))
        (root/"negative.lock").write_bytes(prior)
        reply=run(args.host,"apply",signed,root/"trust.json",root/"negative.json",root/"negative.lock",error=error)
        if prior!=(root/"negative.lock").read_bytes():raise RuntimeError("failed plan overwrote prior lock")
        save(root/(owner+".json"),reply)
        # The identical invalid request and previous profile are replayed by
        # Android against a private chosen.lock, not a shared player library.
        bad=root/error.split(".")[-1]
        bad.mkdir()
        shutil.copytree(signed,bad/"library")
        for src,dst in ((root/"trust.json","trust.json"),(root/"negative.json","profile.json"),(root/"on/profile.json","previous.json")):
            shutil.copyfile(src,bad/dst)
        save(bad/"result.json",dict(ok=False,error=reply))
        print(owner,error)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ("base","host","key","out"):parser.add_argument("--"+arg,type=Path,required=True)
    build(parser.parse_args())
