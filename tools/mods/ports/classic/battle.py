"""Q05P -> M19 encounter probe on a real private save. Never modify original archives or saves."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"dev"))
from player import displays, atomic, require, sha, REPO

SLOT="1c2186265d30dd50464d3ab1ed9b3a2bfcf0498ba7673f770edce9380c74b940"


def test(args,case,out,opponent):
    logs=out/"logs"
    logs.mkdir(parents=True)
    (out/"save").mkdir()
    shutil.copyfile(args.slot,out/"save/99.dat")
    (out/"run.txt").write_text("5000 0 0 0\n",encoding="ascii")
    (out/"waypoints.txt").write_text("scene Q05P\n2400 800\n",encoding="ascii")
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_","VK_","SDL_"))}
    env.update(PAL4_TEST_DISPLAY="1",PAL4_PC_LIVE_WAYPOINTS="1",PAL4_MOD_ROOT=case["root"],
               PAL4_MOD_LOG=str(out/"hits.jsonl"),__COMPAT_LAYER="HIGHDPIAWARE")
    command=[args.exe,"--hidden","--data",args.data,"--save-root",out,"--logs",logs,
             "--load-slot","99","--test-loaded-story","161100","--test-story-choice-first","--test-combat-normal",
             "--test-world-map-destination","19","--test-story-speed-10x","--test-combat-inputs",
             "--test-combat-seed","1","--test-game-seed","1","--route",out/"run.txt",
             "--route-waypoints",out/"waypoints.txt","--test-route-camera-relative",
             "--width","400","--height","300","--audio-backend","null","--test-seconds",str(args.seconds),
             "--test-stop-on-combat"]
    atomic(out/"inputs.json",dict(command=list(map(str,command)),displays=displays(),lock=case["digest"]))
    with (out/"output.log").open("wb") as dest:
        result=subprocess.run(command,cwd=REPO,env=env,stdout=dest,stderr=subprocess.STDOUT,timeout=args.seconds+90)
    validate(args,case,out,opponent,result.returncode)


def validate(args,case,out,opponent,code):
    logs=out/"logs"
    require(sha(args.slot.read_bytes())==sha((out/"save/99.dat").read_bytes())==SLOT,"slot","changed")
    require((logs/"runtime.log").exists(),"boot",str(out/"output.log"))
    trace=(logs/"runtime.log").read_text("utf8",errors="replace")
    for mark in ("desktop=3840x2160","saved_display_restore=skipped","scene=Q05/Q05P",
                 "EVF push world=Q05 entry=void func1026()", "WorldMap destination queued=M19",
                 "Loaded original arena resources M19/1"):
        require(mark in trace,"route",mark)
    require(json.loads((out/"hits.jsonl").read_bytes().splitlines()[0])["lock"]==case["digest"],"lock","mismatch")
    if args.intro_only:
        require("original CSB loaded module=M19" in trace and "member=46619.mp3" in trace
                and "member=46620.mp3" in trace and "fatal=" not in trace,"dialogue","missing or failed")
        stopped=(logs/"test-combat-stop.json").is_file()
        print(json.dumps(dict(sha=SLOT,lock=case["digest"],intro=True,observedBattle=stopped,
                              scope="Q05P to M19/1 and first two dialogue samples only")))
        return
    enemies=set()
    for line in (logs/"combat-inputs.jsonl").read_bytes().splitlines():
        row=json.loads(line)
        if row.get("world")=="M19" and row.get("combat_request_assigned") and row.get("actors"):
            enemies={actor["record_id"] for actor in row["actors"] if not actor["player"]}
            if enemies:
                break
    requested=[line for line in trace.splitlines() if line.startswith("game call 92 story 161100 ")]
    require(requested==[f"game call 92 story 161100 i:{opponent} i:1"],"opponent",str(requested))
    stop=json.loads((logs/"test-combat-stop.json").read_bytes())
    require(code==5 and stop["actors"]>=2 and (not enemies or enemies=={opponent}),
            "diagnostic",str((stop,enemies)))
    receipt=dict(sha=SLOT,lock=case["digest"],opponent=opponent,returncode=code,
                 request=requested,stop=stop,finished=False)
    atomic(out/"evidence.json",receipt)
    print(receipt,flush=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for label in ("exe","slot","data","mix","output"):
        p.add_argument("--"+label,required=True,type=Path)
    p.add_argument("--seconds",type=int,default=1800)
    p.add_argument("--case",default="set1",help="Generation with the encounter edit (set5 in P4)")
    p.add_argument("--intro-only",action="store_true",help="Probe loaded scene and dialogue only")
    p.add_argument("--read-intro",action="store_true",help="Inspect the existing case trace, never restart")
    args=p.parse_args()
    require(sha(args.slot.read_bytes())==SLOT,"slot","use the Q05P 161100 pre-exit checkpoint")
    cases=json.loads((args.mix/"report.json").read_bytes())["cases"]
    if args.read_intro:
        args.intro_only=True
        validate(args,cases[args.case],args.output/args.case,2726,None)
        sys.exit(0)
    for tag,id_ in ((args.case,2726),("base",2573)):
        test(args,cases[tag],args.output/tag,id_)
        if args.intro_only:
            break
