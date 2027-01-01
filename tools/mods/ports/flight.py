"""Read live per-site counters while crossing the real M13 WorldMap. Private test slots only."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE/"view"),str(HERE.parent/"dev")]
from world_map import prepare, check
from player import Player, displays, atomic, require, REPO
from evidence import snapshot


class MapSession(Player):
    def __init__(self, folder, args, candidate):
        dev=folder/"dev"
        prepare(dev/"private",args.slot)
        self.root=dev
        (dev/"logs").mkdir()
        options=json.loads((dev/"private/args.json").read_bytes())[:-2]
        options+=["--test-combat-inputs","--test-game-seed","1","--test-combat-seed","1"]
        options[options.index("--logs")+1]=str(dev/"logs")
        env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_","VK_","SDL_"))}
        env.update(PAL4_PC_LIVE_WAYPOINTS="1",PAL4_TEST_DISPLAY="1",PAL4_MOD_ROOT=candidate["root"],
                   PAL4_MOD_DEV=str(dev),PAL4_MOD_LOG=str(dev/"hits.jsonl"),__COMPAT_LAYER="HIGHDPIAWARE")
        atomic(folder/"monitors.json",displays())
        atomic(dev/"preview.json",dict(lock=candidate["digest"],command=options))
        with (dev/"stdout.log").open("wb") as out,(dev/"stderr.log").open("wb") as err:
            self.process=subprocess.Popen([args.exe,"--data",args.data,*options],cwd=REPO,env=env,stdout=out,stderr=err)


def run(args):
    args.output.mkdir(parents=True)
    cases=json.loads((args.mix/"report.json").read_bytes())["cases"]
    result={}
    for name in (args.view,"base"):
        entry=cases[name]
        folder=args.output/name
        player=MapSession(folder,args,entry)
        try:
            state=player.send("status")
            require(state["lockSha256"]==entry["digest"],"bad.lock",name)
            display=player.check_display()
            trace=player.root/"logs/runtime.log"
            for _ in range(10):
                log=trace.read_text(encoding="utf8",errors="replace")
                if "Loaded original arena resources Q04/Q04C" in log:
                    break
                # Sample while travelling and again after the arena transition, not
                # during the loading screen where no game framebuffer is available.
                step_size=12 if state["scene"]["state"]==11 else 40
                if state["frame"]>=100:
                    step_size=420
                state=player.send("resume",frames=step_size)
                print(name,state["frame"],state["scene"]["world"],state["scene"]["state"],flush=True)
                if state["scene"]["state"]==11:
                    snapshot(player,state,folder/(str(state["frame"])+".png"))
                counters=player.send("status")
                atomic(folder/"last.json",dict(hits=counters.get("engineHits",{}),
                                               failures=counters.get("engineFailures",{}),frame=state["frame"]))
            status=player.send("status")
            with (player.root/"logs/route-inputs.jsonl").open(encoding="utf8") as stream:
                samples=sum(json.loads(line).get("application_state_id")==11 for line in stream)
            result[name]=dict(hits=status.get("engineHits",{}),failures=status.get("engineFailures",{}),
                              lock=status["lockSha256"],frame=state["frame"],display=display,mapSamples=samples)
            atomic(args.output/"report.json",result)
        finally:
            player.close()
        check(player.root)
        require(not result[name]["failures"],"map.hook",str(result[name]["failures"]))
    require(0<result[args.view]["mapSamples"]<result["base"]["mapSamples"],"flight.duration",str(result))
    for key in ("2305f8783259daff","82cf429930818526","9c46416e04716c7b"):
        hits=result[args.view]["hits"]
        require(any(key in k and v["count"]>0 for k,v in hits.items()),"unhit",key)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("exe","data","slot","output","mix"):
        p.add_argument("--"+k,type=Path,required=True)
    p.add_argument("--view",default="set0")
    run(p.parse_args())
