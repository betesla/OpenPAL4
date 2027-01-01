"""Private VK M01 acceptance. Requires the --test-map M01/1 archive and the original outfit locks."""
import argparse
import json
from pathlib import Path
import re
import sys
import uuid

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"dev"))
from player import Player, atomic
from visual import observe
from evidence import settlement, snapshot


def check(ok,reason):
    if not ok:
        raise RuntimeError(reason)


def main(args):
    root=args.root.resolve()
    receipt=json.loads((root/"verified.json").read_bytes())
    lock=json.loads((root/"lock.json").read_bytes())
    stage=json.loads((root/"stage.json").read_bytes())
    check(stage["testMap"]=="M01/1" and len(receipt["outfit"])==4,"Need M01 test package with all outfits")
    out=args.output.resolve()
    out.mkdir(parents=True,exist_ok=False)
    p=Player(out,args.exe,args.data,args.fixture/"save/10.dat")
    try:
        state=p.start(dict(root=str(root),digest=receipt["lockSha256"]))
        def log():
            return (p.root/"logs/runtime.log").read_text("utf8",errors="replace")
        check("save loaded slot=0 scene=M01/1 leader=2" in log(),"Not the private 106 fixture")
        samples={}
        for _ in range(120):
            lines=log()
            check("stage rejected:" not in lines,"Private stage rejected; see logs/runtime.log")
            if "stage exit key=scene/assetcheck" in lines:
                break
            played=re.findall(r"stage sample key=scene/assetcheck [^\n]*actor=probe [^\n]*clip=(solo[1-5]) time=([\d.]+)",lines)
            if played and played[-1][0] not in samples:
                clip,seconds=played[-1]
                check(26<=float(seconds)<28,"Unexpected private clip time")
                samples[clip]=snapshot(p,state,out/(clip+".png"))
            state=p.send("resume",frames=8)
        else:
            raise RuntimeError("Stage did not exit; see logs/runtime.log")
        check(list(samples)==[track["clip"] for track in stage["tracks"]],"Missing or reordered animation")
        check(len({pic["sha256"] for pic in samples.values()})==5,"Identical stage frames")
        check("stage asset key=scene/assetcheck owner=local.feaststage instance=probe model=asset:dml clips=5" in lines,
              "Wrong actor scope")
        check(re.search(r"stage exit key=scene/assetcheck t=5\.5(?:0*)? removed=1\b",lines),"Actor handle not removed")
        check(lines.count("stage enter key=scene/assetcheck")==1 and state["scene"]["state"]==1,
              "Exploration did not resume exactly once")
        restored=snapshot(p,state,out/"restored.png")
        view=observe(p,out,False,{})
        buttons=[c for c in view["visual"]["controls"] if c["owner"]=="local.feaststage"]
        check(len(buttons)==10 and all(c["hit"] and not c["overlap"] for c in buttons),
              "Missing or occluded stage buttons: "+str([(c["id"],c["hit"],c["overlap"]) for c in buttons]))
        tag=uuid.uuid4().hex
        hit=p.send("replay",hits=1,runId=tag)
        check(hit["runId"]==tag and hit["scene"]["state"]==3,"Original battle did not resume")
        battle=snapshot(p,hit,out/"battle.png")
        events=[json.loads(line) for line in (p.root/"hits.jsonl").read_bytes().splitlines()]
        settled=settlement(p.root,tag,[e for e in events if e["event"]=="hit" and e["runId"]==tag])
        check(any(1003 in (r["sourceRole"],r["targetRole"]) for r in settled),"No live 106 settlement")
        assets=set()
        for e in events:
            if e["event"]!="actor.asset":
                continue
            owner=lock["resources"][e["key"]]
            check(e["source"]==owner and owner in receipt["outfit"] and e["lock"]==receipt["lockSha256"]
                  and e["digest"]==lock["packages"][owner]["digest"],"Contaminated actor generation")
            assets.add(e["key"])
        for name in ("106.dff","106_shadow.dff","c01.anm","z01.anm"):
            check("actors/palactor/106/"+name in assets,"Missing original overlay "+name)
        check(log().count("stage enter key=scene/assetcheck")==1,"Unexpected stage restart")
        p.verify_inputs()
        atomic(out/"proof.json",dict(pid=p.process.pid,inputs=p.inputs,display=p.check_display(),
               samples=samples,restored=restored,controls=buttons,overlay=view["overlay"],
               battle=battle,lock=receipt["lockSha256"],
               officialAssets=sorted(assets),settlement=settled))
        print("PASS: five local clips, stage removal, restored 106 outfit and original battle")
    finally:
        p.close()


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for field in ("root","output","fixture","exe","data"):
        parser.add_argument("--"+field,required=True,type=Path)
    main(parser.parse_args())
