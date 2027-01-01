"""Join independent receipts. Does not manufacture play evidence from package metadata."""
import argparse
import json
from pathlib import Path
from combine import read, require, digest


def verify(a):
    root=a.root
    lookup=read(Path(__file__).with_name("sources.json"))
    require(len(lookup["entries"])==13,"publisher")
    mix=read(a.mix/"report.json")
    cases=mix["cases"]
    device=read(a.device/"device.json")
    require(device["plans"]=={name:c["digest"] for name,c in cases.items()} and
            device["checks"]==mix["checks"] and len(cases)==7 and len(mix["checks"])==11,
            "cross-platform plans or activation")
    conflict=mix["conflict"]
    require(mix["signed"]==13 and len(cases["all"]["enabled"])==11 and
            conflict["unchanged"] and conflict["disabled"]=="local.feaststage" and
            len(conflict["overlap"])==7,"real stage conflict")
    hashes={}
    for case in cases.values():
        generation=Path(case["root"])
        plan=read(generation/"plan.json")
        require(plan["lockSha256"]==case["digest"] and plan["lock"]==read(generation/"lock.json"),"lock")
        for name,entry in plan["lock"]["packages"].items():
            path=a.mix/"input/library"/(name+".p4mod")
            if name not in hashes:
                hashes[name]=digest(path)
            require(hashes[name]==entry["digest"],name,"package mismatch")
    require(len(hashes)==13,"package inventory")
    classic=read(root/"classic/verify.json")
    layout=read(a.layout/"layout.json")
    old,new=(layout["proof"][version] for version in ("1.0.0","1.0.1"))
    require(layout["rollback"] and old["frame"]==new["frame"]==45 and
            old["lock"]==cases["set1"]["digest"]!=new["lock"] and
            old["view"]["sha256"]!=new["view"]["sha256"],"layout comparison")
    for capture in (old,new):
        view=capture["view"]
        require((view["width"],view["height"])==(800,600) and
                digest(Path(view["path"]))==view["sha256"],"changed HUD capture")
    intro=read(root/"intro.json")
    require(intro["intro"] and intro["lock"]==cases["set1"]["digest"],"M19 entry")
    require(classic["verifiedMember"]["sha256"]==classic["anchor"]["output"] and
            classic["anchor"]["old"]==[2573,1] and classic["anchor"]["new"]==[2726,1] and
            classic["expiredHandleRejected"] and classic["voiceLevels"]==[80,75,80,0,100,80],"classic")
    events=read(a.events/"verified.json")
    require(events["voices"]==62 and events["cast"]==160 and len(events["tracks"])==5 and
            events["actions"]==10 and events["offline"]==cases["set3"]["enabled"],"event tests")
    actor=read(a.actor/"manager.json")
    require(actor["overlap"]==actor["chosen"]==122 and
            actor["cases"]["enabled"]["lockSha256"]==cases["set4"]["digest"],"actor conflict")
    pixels=read(a.actor/"comparison.json")
    for model in ("106","107"):
        for frame in ("field","battle"):
            require(pixels[model+"-enabled"][frame]["pixels"]>0 and
                    pixels[model+"-disabled"][frame]["pixels"]==0,"outfit switch")
        def proof(name):
            return read(a.actor/(name+"-"+model)/"proof.json")
        base=proof("base")
        for stage in ("enabled","disabled"):
            run=proof(stage)
            require(all(base[key]==run[key] for key in ("inputs","frames","settlement")) and
                    bool(run["assets"])==(stage=="enabled"),"different gameplay",model,stage)
    photo=read(a.camera/"camera.json")
    primary=photo["set0"]
    key="@engine/native::32cb711bf681e01a.frame(i32)->i32"
    require(primary["lock"]==cases["set0"]["digest"] and primary["pixels"]>0 and
            not primary["failures"] and primary["hits"][key]["count"]>0 and
            [s["generation"] for s in primary["steps"]]==[2,3] and
            not primary["steps"][0]["hits"] and primary["steps"][1]["hits"][key]["count"]>0 and
            all(not s["failures"] for s in primary["steps"]),"camera")
    combined=photo["all"]
    ledger=[json.loads(row) for row in (a.camera/"all/player-001/hits.jsonl").read_bytes().splitlines()]
    reads=[row for row in ledger if row["event"]=="actor.asset"]
    require(combined["lock"]==cases["all"]["digest"]==ledger[0]["lock"] and
            combined["hits"][key]["count"]>0 and not combined["failures"] and
            all(r["lock"]==combined["lock"] and hashes[r["source"]]==r["digest"] for r in reads) and
            any(r["key"]=="actors/palactor/106/106.dff" and r["source"]=="local.lm107_106"
                for r in reads),"combined chapter")
    for name in ("base","set0","all"):
        require(digest(Path(photo[name]["view"]["path"]))==photo[name]["view"]["sha256"],"changed capture",name)
    export=read(root/"classic/export.json")
    require(export["lock"]==cases["set1"]["digest"] and
            digest(Path(export["output"]))==export["read"]["sha256"]==classic["anchor"]["output"]
            and "PASS M19.func2001 services=216 changed=giAddCombatMonster.arg0:2573->2726" in
            (root/"classic/interpreter.log").read_text(encoding="utf8"),"M19 interpreter")
    flight=read(a.flight/"report.json")
    for tag in ("base","set0"):
        trace=(a.flight/tag/"dev/logs/runtime.log").read_text(encoding="utf8",errors="replace")
        require(trace.count("WorldMap destination queued=")==1 and "WorldMap destination queued=Q04" in trace
                and "Loaded original arena resources Q04/Q04C" in trace and not flight[tag]["failures"]
                and flight[tag]["lock"]==cases[tag]["digest"],"arrival",tag)
    require(0<flight["set0"]["mapSamples"]<flight["base"]["mapSamples"] and
            flight["set0"]["hits"]["@engine/native::9c46416e04716c7b.frame(i32)->i32"]["count"]>0,"map")
    online=read(a.parallel/"rules.json")
    require(online["cases"]==31 and online["lock"]==cases["set2"]["digest"] and
            read(root/"loopback/evidence.json")["draws"]==[2,1,2],"network sandbox")
    result={"scope":"migration experiments only, not game or release certification",
            "source":lookup["revision"],"signed":hashes,"cases":len(cases),"abi":device["abi"],
            "runtimeReplies":len(device["checks"]),"activeExtensions":len(cases["all"]["enabled"]),
            "collisions":[len(conflict["overlap"]),actor["overlap"]],
            "layoutFrame":old["frame"],"voiceRollback":layout["rollback"],
            "m19Intro":intro["intro"],"m19BattleObserved":intro["observedBattle"],
            "cameraPoseHits":primary["hits"][key]["count"],"combinedPoseHits":combined["hits"][key]["count"],
            "combinedActorReads":len(reads),"combinedLock":combined["lock"],
            "flightSamples":{tag:flight[tag]["mapSamples"] for tag in ("base","set0")}}
    print(json.dumps(result,indent=2))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("root","mix","device","actor","camera","flight","parallel","events","layout"):
        p.add_argument("--"+name,type=Path,required=True)
    verify(p.parse_args())
