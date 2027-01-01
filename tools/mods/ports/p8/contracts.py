"""Read verified archives only. Generate per-work contract reports and compare older hosts."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

TOOLS=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(TOOLS), str(TOOLS/"ports/p7")]
from stage import members
from capability_hints import infer


def run(*args):
    p=subprocess.run(args,capture_output=True,timeout=60)
    if p.returncode:
        raise RuntimeError((p.stderr or p.stdout)[:500])
    return json.loads(p.stdout)["data"]


def audit(host,profile):
    result={}
    available=run(host,"capabilities")
    lock=run(host,"plan",profile/"library",profile/"trust.json",profile/"profile.json")["lock"]
    for owner in lock["order"]:
        src=profile/"library"/(owner+".p4mod")
        digest=run(host,"inspect",src,profile/"trust.json")["digest"]
        data=src.read_bytes()
        if digest!=hashlib.sha256(data).hexdigest() or digest!=lock["packages"][owner]["digest"]:
            raise RuntimeError("package changed: "+owner)
        files=members(data)
        manifest=json.loads(files["mod.json"])
        row=infer(manifest,files,available,lock["capabilities"])
        result[owner]=dict(**row,version=manifest["version"],digest=digest,
                           selected=sum(v==owner for v in lock["resources"].values()))
    return dict(contracts=result,flags=lock["capabilities"],degraded=lock["degraded"])


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host",type=Path,required=True)
    parser.add_argument("--out",type=Path,required=True)
    parser.add_argument("profiles",nargs="+",type=Path)
    args=parser.parse_args()
    reports={str(p):audit(args.host,p) for p in args.profiles}
    args.out.write_text(json.dumps(reports,ensure_ascii=False,indent=2),encoding="utf8")
    for name,profile in reports.items():
        print(name,len(profile["flags"]),"active flags")
        for owner,row in profile["contracts"].items():
            print(owner,row["version"],row["selected"],"missing",row["missing"],
                  "optional skipped",row["degraded"],"undeclared",row["undeclared"])
            if row["missing"]:
                raise ValueError("unavailable contract")
