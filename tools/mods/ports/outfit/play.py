"""Cold Windows VK checks on real manager generations with a competing installed outfit."""
import argparse
import json
from pathlib import Path
import sys

TOOLS = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(TOOLS/"actors"),str(TOOLS/"manager"),str(TOOLS)]
from manager import Manager, ManagerError, atomic, read
from verify_swim import play, compare, check


def verify(args):
    root = args.output
    root.mkdir(parents=True, exist_ok=False)
    m = Manager(root/"manager",args.host)
    trust = read(args.profile/"trust.json",{})
    profile = read(args.profile/"profile.json",{})
    package = "demo.swim"
    trust[package] = read(args.proof/"trust.json",{})[package]
    entries=[]
    for name, key in trust.items():
        folder=args.packages if name==package else args.profile/"library"
        m.trust_package(name,name,key)
        entries.append(dict(author=name,id=name,path=folder/(name+".p4mod")))
    m.install_batch(entries,approved_authors=list(trust))
    check(not m.status()["planned"],"Installing a package must not enable it")
    clean=dict(base="pal4.base",enabled=[])
    base=m.preview(clean)
    m.activate(base)
    current=m.preview(profile)
    costume=current["plan"]["lock"]
    check(costume==read(args.profile/"profile.lock",None),"unexpected outfit owner")
    m.activate(current)
    before=m.status()
    both=dict(profile,enabled=profile["enabled"]+[package])
    try:
        m.preview(both)
    except ManagerError as err:
        conflict=err.diagnostic["cause"]
        check(conflict["code"]=="resource.choice" and m.status()==before,"conflict must not change the plan")
    else:
        raise RuntimeError("conflicting models were silently combined")
    other=m.preview(dict(clean,enabled=[package]))["plan"]["lock"]
    keys={k for k,v in costume["resources"].items() if v in profile["enabled"] and other["resources"].get(k)==package}
    check(keys and conflict["field"].split(".",1)[1] in keys, "invalid conflict")
    winners={k:costume["resources"][k] for k in keys}
    selected=m.preview(dict(both,resources=winners))
    check(all(selected["plan"]["lock"]["resources"][k]==v for k,v in winners.items()),"selection lost")
    check(m.status()==before,"preview must be read only")
    restored=m.preview(clean)
    m.activate(restored)
    check(restored["plan"]["lock"]==base["plan"]["lock"],"disable changed base")
    check(m.rollback()["planned"]==before["planned"],"failed to restore outfit generation")
    cases={n:dict(root=c["root"],lockSha256=c["plan"]["lockSha256"])
           for n,c in (("base",base),("enabled",current),("disabled",restored))}
    atomic(root/"manager.json",dict(cases=cases,conflict=conflict,overlap=len(keys),chosen=len(winners)))
    print("manager transaction passed; competing resources:",len(keys),flush=True)
    comparison={}
    for model in ("106","107"):
        owner=costume["resources"][f"actors/palactor/{model}/{model}.dff"]
        digest=costume["packages"][owner]["digest"]
        runs={n:play(args,c,n,digest if n=="enabled" else None,model,owner=owner,
                     resource_lock=costume) for n,c in cases.items()}
        for tag in ("enabled","disabled"):
            diff=compare(runs["base"],runs[tag])
            for frame in ("field","battle"):
                check((diff[frame]["pixels"]>0)==(tag=="enabled"),f"{model} {tag} {frame}: {diff}")
            comparison[model+"-"+tag]=diff
        atomic(root/"comparison.json",comparison)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("host","profile","packages","proof","output","exe","data","fixture"):
        parser.add_argument("--"+key,type=Path,required=True)
    verify(parser.parse_args())
