"""Cross-check signed plans and runtime evidence. Never infer game success from an install."""
import argparse
from pathlib import Path
import json
from combine import read, digest, require


def capture(row):
    require(digest(Path(row["path"]))==row["sha256"],"changed capture",row["path"])


def check(a):
    aggregate=read(a.combo/"mix/combined.json")
    mix=read(a.combo/"mix/report.json")
    cases=mix["cases"]
    account=read(a.work/"result.json")
    device=read(a.device/"device.json")
    compat=read(a.root/"compatibility.json")
    require(not compat["abiErrors"] and not compat["semanticDelta"]["lost"] and
            not compat["migration"]["lostReplace"] and not compat["migration"]["lostFrameFingerprints"],
            "native SDK regression")
    require(device["plans"]=={name:item["digest"] for name,item in cases.items()}
            and device["checks"]==mix["checks"] and "PASS launcher JNI" in device["launcher"]
            and "PASS (real CSB VM" in device["story"],"different platform results")
    require(account["rollback"] and account["conflictRejected"] and len(account["families"])==4,
            "family decision")
    mixed=read(Path(cases["all"]["root"])/"lock.json")
    require(read(Path(cases["work"]["root"])/"lock.json")==read(Path(account["workRoot"])/"lock.json"),
            "different work selection")
    for tag,case in cases.items():
        plan=read(Path(case["root"])/"plan.json")
        require(case["digest"]==plan["lockSha256"] and plan["lock"]==read(Path(case["root"])/"lock.json"),
                "candidate changed",tag)
    for part in account["work"]["packages"]:
        require(part["sha256"]==mixed["packages"][part["id"]]["digest"]==
                digest(a.combo/"stage/library"/(part["id"]+".p4mod")),"costume generation")
    stage=read(a.stage/"proof.json")
    require(stage["lock"]==read(a.combo/"stage/verified.json")["lockSha256"] and
            len(stage["samples"])==5 and stage["settlement"],"stage lifecycle")
    require(len(stage["controls"])==10 and all(c["hit"] and not c["overlap"] for c in stage["controls"]),
            "stage controls")
    for image in [*stage["samples"].values(),stage["restored"],stage["battle"],stage["overlay"]]:
        capture(image)
    for tag,outcome in (("battle",1),("cancel",-1)):
        trace=(a.story/tag/"logs/runtime.log").read_text(encoding="utf-8",errors="replace")
        require(trace.count("story receipt="+str(outcome))==1 and
                ("story restored party=" in trace)==(tag=="battle") and "story action failed" not in trace,
                "chapter handoff",tag)
    replay=a.replay.read_text(encoding="utf8",errors="replace")
    for token in ("PASS signed stale baseline rejected","PASS conflicting owners refused",
                  "PASS player replay merged","PASS player replay pacing","PASS player replay base"):
        require(token in replay,"missing VM replay",token)
    layout=read(a.layout/"layout.json")
    for row in layout.values():
        capture(row["overlay"])
    require("BtnSystem" in layout["1.0.0"]["overlap"]["reset"] and
            not any(layout["1.0.1"]["overlap"].values()),"HUD overlap")
    mcp=read(a.mcp/"mcp.json")
    capture(mcp["observation"]["overlay"])
    require(mcp["timeout"]["error"]["code"]=="preview.timeout" and
            mcp["info"]["projectRevision"]==layout["1.0.1"]["lock"],"MCP recovery")
    flight=read(a.flight/"flight.json")
    require(0<flight["set0"]["duration"]<flight["base"]["duration"],"map navigation")
    for tag in ("set0","base"):
        route=flight[tag]
        require(route["lock"]==cases[tag]["digest"] and route["frames"]["airborne"]["scene"]["flying"]
                and route["frames"]["arrival"]["scene"]["name"]=="Q04C","flight state",tag)
        for sample in route["frames"].values():
            capture(sample["overlay"])
    encounter={}
    for tag,opponent in (("set5",2726),("base",2573)):
        probe=read(a.encounter/tag/"evidence.json")
        require(probe["opponent"]==opponent and probe["lock"]==cases[tag]["digest"]
                and probe["stop"]["actors"]>=2 and probe["returncode"]==5 and not probe["finished"]
                and probe["request"]==[f"game call 92 story 161100 i:{opponent} i:1"],"encounter",tag)
        encounter[tag]=opponent
    compact=read(a.lossless)
    require(compact["keys"]==account["resources"]==len(compact["sha256"]) and
            compact["after"]<compact["before"] and compact["after"]<=64<<20 and
            all(compact["frames"][model+"-"+tag][frame]["pixels"]==0 for model in ("106","107")
                for tag in ("previous","disabled") for frame in ("field","battle")), "lossless package")
    camera=read(a.camera/"camera.json")
    capture(camera["all"]["view"])
    hits=[json.loads(line) for line in (a.camera/"all/player-001/hits.jsonl").read_bytes().splitlines()]
    assets=[h for h in hits if h.get("event")=="actor.asset"]
    require(assets and all(h["lock"]==aggregate["lock"] and
            h["digest"]==mixed["packages"][h["source"]]["digest"] for h in assets)
            and camera["all"]["lock"]==cases["all"]["digest"]==aggregate["lock"]
            and not camera["all"]["failures"] and camera["all"]["hits"],"combined runtime")
    return dict(scope="PC VK gameplay + Android native host/JNI; not a release or ARM gameplay certification",
        packages=mix["signed"],extensions=aggregate["active"],plans=len(cases),replies=len(mix["checks"]),
        android=[device["api"],device["abi"]],jni=device["launcher"],lock=aggregate["lock"],
        work=dict(families=len(account["families"]),resources=account["resources"]),
        clips=list(stage["samples"]),story=["merge","drift","cancel","battle","restore"],
        voice={key:row["overlap"] for key,row in layout.items()},
        flightDestination=flight["set0"]["frames"]["arrival"]["scene"]["name"],
        encounterEntry=encounter,compact={k:compact[k] for k in ("before","after","unique","keys","lock")},
        combinedReads=len(assets),mcpFrame=mcp["observation"]["frame"],sdk=compat["current"]["sdk"])


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("root","combo","work","device","stage","story","replay","layout","flight","mcp","camera",
                 "encounter","lossless"):
        p.add_argument("--"+name,type=Path,required=True)
    print(json.dumps(check(p.parse_args()),ensure_ascii=False,indent=2))
