"""Recheck P8 artifacts without starting a player. Never treat a plan as a draw."""
import argparse
import json
from pathlib import Path
import re
from types import SimpleNamespace

from freeze import fingerprint, verify


def require(value, what):
    if not value:
        raise ValueError(what)


def load(path):
    return json.loads(path.read_bytes())


def text(path):
    return path.read_text(encoding="utf8",errors="replace")


def rows(path):
    with path.open(encoding="utf8") as f:
        for line in f:
            yield json.loads(line)


def check_image(record):
    require(fingerprint(Path(record["path"]))==record["sha256"],record["path"])


def audit(a):
    root=a.root
    sealed=root/"frozen"
    verify(SimpleNamespace(out=sealed))
    runs={key:Path(value) for key,value in load(a.runs).items()}
    signed=root/"feast/signed"
    lock=load(signed/"profile.lock")
    digest=fingerprint(signed/"profile.lock")
    parity=load(root/"parity.json")
    installation=load(root/"pc-install/receipt.json")
    compat=load(sealed/"author/compatibility.json")
    migration=compat["migration"]
    baseline=load(a.baseline)
    require(migration["baselineHash"]==baseline["catalogHash"] and
            compat["unresolved"]<=baseline["unresolved"],"semantic coverage regression")
    require(compat["complete"] and not compat["failed"] and not compat["changed"] and
            not any(migration[k] for k in ("removed","lostFrameFingerprints","lostReplace","retired","declaredResultChanged")),
            "native compatibility")
    require(installation["rollback"] and installation["lockSha256"]==digest==parity["feast/signed"]["lock"],
            "installation and runtime identity")
    require(len(lock["packages"])==6 and len(installation["seeds"])==5,"package set")
    for owner,rec in lock["packages"].items():
        require(fingerprint(signed/"library"/(owner+".p4mod"))==rec["digest"],owner)
    report=load(root/"contracts.json")[str(signed)]
    require(all(not r["missing"] and not r["undeclared"] for r in report["contracts"].values()),"unresolved contracts")
    result=dict(seal=fingerprint(sealed/"seal.json"),lock=digest,packages=lock["packages"],
                capabilities=len(lock["capabilities"]),resources=len(lock["resources"]),
                compatibility=compat["sdk"],unresolved=compat["unresolved"],plans={k:v for k,v in parity.items() if isinstance(v,dict)},
                paths={k:str(v) for k,v in runs.items()})
    require(len(result["plans"])>=11 and parity["story/profiles/trio"]==parity["story/profiles/reverse"],
            "missing plans or unstable ordering")
    require(all("passed" in v for v in parity.values() if isinstance(v,str)),"native contracts")
    result["responses"]=sum(v["events"] for v in result["plans"].values())
    for k,marker in (("branches","PASS signed branches=5 previews=2 packages=6 retry=ok space=ok reuse=ok rollback=ok"),
                     ("storage","PASS p8 immutable=ok shared=ok crossprocess=ok gc=ok"),
                     ("transport","PASS 1488 unique blocks over HTTPS")):
        require(marker in text(runs[k]),k)
        result[k]=fingerprint(runs[k])

    stock=load(runs["stock"]/"proof.json")
    require(stock["pixels"]==0 and stock["frame"]==45,"stock regression")
    check_image(stock["image"])
    result["stock"]=stock
    for model in ("106","107"):
        case=runs[model]
        proof=load(case/"proof.json")
        require(proof["source"] in installation["seeds"] and len(proof["shots"])==4,"unverified trial")
        for shot in proof["shots"]:
            check_image(shot["image"])
        actor=case/"player-001"
        hit=next(v for v in rows(actor/"hits.jsonl") if v.get("key")==f"actors/palactor/{model}/{model}.dff")
        owner=hit["source"]
        require(hit["lock"]==digest and owner==lock["resources"][hit["key"]] and
                hit["digest"]==lock["packages"][owner]["digest"],"wrong model source")
        draws=[v for v in rows(actor/"actor-draw.jsonl") if v.get("event")=="native.draw" and
               v.get("model")==model and v["prepared"] and not v.get("shadow")]
        require(draws,"no actual model draw")
        result[model]=dict(owner=owner,drawRows=len(draws),frame=proof["shots"][-1]["image"])
    require(result["106"]["frame"]["sha256"]!=result["107"]["frame"]["sha256"],"duplicate images")

    mixed=load(root/"feast/mixed/matrix.json")
    require(mixed["oldHostFailure"]["code"]=="capability.missing" and mixed["legacy"],"legacy regression")
    result["matrix"]=mixed
    for case,expected in [("festival",digest),("mixed",mixed["lock"]),("show",parity["feast/trio"]["lock"])]:
        observed=load(runs[case]/"observed.json")
        require(observed["exe"]==fingerprint(sealed/"windows/pal4-windows-vulkan.exe") and
                expected==observed["lock"],"wrong host or plan: "+case)
        for shot in observed["shots"]:
            check_image(shot)
        log=text(runs[case]/"player-001/logs/runtime.log")
        require("stage rejected" not in log and log.count("stage exit key=")==log.count("stage enter key=")>0,case)
        result[case]=dict(frames=len(observed["shots"]),charges=re.findall(r"venue commit .*?amount=(\d+) before=(\d+) after=(\d+) base=(\d+)",log))
        if case!="show":
            require(len(result[case]["charges"])==2 and "submitted" in log,"missing payments or effects")
        if case=="mixed":
            require(all(v in log for v in ("camera/layer/shake","view/observer release","view/assembly submitted")),"composition")
    for key in ("view","combinedView"):
        rootView=runs[key]
        eye=text(rootView/"observer/player-001/logs/runtime.log")
        route=text(rootView/"flight/dev/logs/runtime.log")
        require("viewport.request owner=" in eye and "view/observer mask submitted" in eye,key)
        require(route.count("travel.handoff arrived destination=Q04")==1 and
                route.count("WorldMap destination queued=Q04")==1 and "travel.sample fallback" not in route,key)
        result[key]=dict(eye=load(rootView/"observer/receipt.json")[0]["image"],
                         cruise=load(rootView/"flight/receipt.json")["cruise"]["image"])
    require((runs["off"]/"observer/restore.json").is_file() and
            "camera.provider inset=0" in text(runs["off"]/"observer/player-001/logs/runtime.log"),"fallback")
    for path in ("walk/attachments.json","flight/receipt.json","retire/receipt.json"):
        require(load(runs["layers"]/path),path)

    for name in ("save","await","error","loss","escape","trio"):
        require("PASS P8 "+name in text(runs[name]),name)
    def game_log(key,case):
        game=runs[key]/case/"game"
        receipt=load(game/"receipt.json")
        require(receipt["status"]=="observed" and "saved_display_restore=skipped" in receipt["display"],case)
        return text(game/"logs/runtime.log")
    result["rollback"]={}
    for key,case,expected in (("defeat","loss","loss"),("defeat","loss-continue","loss"),
                              ("escaped","escape","escape"),("exception","error","unknown settlement item")):
        log=game_log(key,case)
        require("story settlement owner=" not in log and expected in log,case)
        if case!="loss-continue":
            require(re.search(r"story isolation (after|error)=.* unchanged=1",log),case)
        if case!="loss":
            require("story node exit=story/nodes/trial mode=original" in log,case)
        result["rollback"][case]=expected
    for case,marker in [("interrupt","story recovery published"),("changed","story checkpoint migrated"),
                        ("enabled","story restore=threshold"),("legacy","story checkpoint migrated"),
                        ("suspended","story checkpoint suspended"),("disabled","game call 75 story 61003")]:
        require(marker in game_log("checkpoint",case),case)
    wait=re.search(r"story wait started ticket=(\d+)",game_log("wait","pause"))
    require(wait and "story await ticket="+wait[1]+" source=event result=cancel" in game_log("wait","await"),"await ticket")
    result["waitTicket"]=wait[1]
    for fixture,case in (("checkout8","retry"),("interrupt8","recover")):
        records=load(root/(fixture+".json"))["layers"][0]["records"]
        wallet=next(d for d in records if d["namespace"]=="wallet")
        require(len(wallet["receipts"])==1 and wallet["receipts"]["ticket.checkout:once"]["amount"]==10 and
                any(d["namespace"]=="wardrobe" for d in records),"wallet and wardrobe")
        require(not any("venue commit " in line for line in load(runs[case]/"observed.json")["events"]),case)
    hot=load(runs["hot"]/"observed.json")
    require(sum("amount=17 before=60 after=43 base=60" in v for v in hot["events"])==1,"hot price")
    result["reloadedLock"]=hot["lock"]
    for name,lines in (("work",61),("composed",62)):
        game=runs[name]/"game"
        rec=load(game/"receipt.json")
        log=text(game/"logs/runtime.log")
        require(rec["status"]=="observed" and rec["until"] in log and
                "test story target reached story=61005 scene=M10/10" in log,name)
        require(log.count('op="dialogue"')==lines and log.count("content room shot=")==46 and
                log.count("story node result=win")==1 and re.search(r"story isolation after=.* unchanged=1",log)
                and log.count("story settlement owner=")==1,name)
        if name=="work":
            require(fingerprint(Path(rec["profile"])/"profile.lock")==digest,"wrong story profile")
        result[name]=dict(dialogue=lines,shots=46,exit="61005 M10/10",log=fingerprint(game/"logs/runtime.log"),
                          nodes=re.findall("story node enter=story/nodes/([a-z]+)",log))
    return result


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("root","runs","out","baseline"):
        parser.add_argument("--"+name,type=lambda p:Path(p).resolve(),required=True)
    args=parser.parse_args()
    data=audit(args)
    args.out.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding="utf8")
    print("PASS frozen artifacts, signed works, draws, routes, cold saves and counterexamples",data["lock"])
