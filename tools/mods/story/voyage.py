"""Real M01 session runner. Isolates the slot, controller state, logs and graphics settings."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

HERE=Path(__file__).resolve().parent
REPO=HERE.parents[2]
sys.path.insert(0,str(HERE.parent / "combat"))
from live import displays, records


def launch(exe, data, source, profile, output, until, timeout=160, extra=None, env_extra=None,
           route=None, seed=1, finish=False):
    monitors=displays()
    output.mkdir(parents=True, exist_ok=False)
    private=output/"private"
    (private/"save").mkdir(parents=True)
    shutil.copyfile(source, private/"save/0.dat")
    logs=output/"logs"
    logs.mkdir()
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_","VK_","SDL_"))}
    env.update(__COMPAT_LAYER="HIGHDPIAWARE",PAL4_TEST_DISPLAY="1",PAL4_TRACE_NORMAL_ATTACK="1",
               PAL4_MOD_LOG=str(output/"hits.jsonl"),PAL4_MOD_ROOT=str(profile))
    env.update(env_extra or {})
    fixtures=REPO/"game/tests/routes/vk_story_fixtures"
    if route is None:
        route=["--route",fixtures/"opening_inputs.txt",
        "--route-waypoints",fixtures/"m01_cave_memory_near_waypoints.txt",
        "--test-route-camera-relative","--test-combat-inputs","--test-combat-seed",1,
        "--test-combat-normal","--test-combat-input-interval",3,"--audio-backend","null",
        "--test-seconds",timeout,"--test-position-scene","M01/1","--test-position",440.653,-65,-780.273,
        "--test-combat-policy","m01-first","--test-chapter-story","--test-story-speed-10x",
        "--test-combat-speed-10x"]
    command=list(map(str,[exe,"--hidden","--data",data,"--logs",logs,"--save-root",private,
        "--load-slot",0,"--test-game-seed",seed,*route,*(extra or [])]))
    receipt=dict(monitors=monitors,command=command,profile=str(profile),until=until)
    start=time.monotonic()
    trace=logs/"runtime.log"
    with (output/"stdout.log").open("wb") as out,(output/"stderr.log").open("wb") as err:
        game=subprocess.Popen(command,env=env,cwd=REPO,stdout=out,stderr=err)
        try:
            while time.monotonic()-start < timeout:
                if trace.is_file():
                    log=trace.read_text("utf-8",errors="replace")
                    if until in log:
                        display=next((s for s in log.splitlines() if s.startswith("test_display ")),"")
                        if "desktop=3840x2160" not in display or "saved_display_restore=skipped" not in display:
                            raise RuntimeError("unexpected private monitor policy: "+display)
                        if finish and game.wait(45):
                            raise RuntimeError(f"unclean game exit: {game.returncode}")
                        receipt.update(status="observed",pid=game.pid,display=display)
                        return receipt
                if game.poll() is not None:
                    raise RuntimeError(f"VK returned {game.returncode} before {until}: {output}")
                time.sleep(.6 if finish else .15)
            raise TimeoutError(f"{until} not reached: {output}")
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(15)
            receipt.update(processExit=game.returncode, elapsed=time.monotonic()-start)
            (output/"receipt.json").write_text(json.dumps(receipt,indent=2),encoding="utf-8")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for flag in ("exe","data","slot","profile","output"):
        p.add_argument("--"+flag,type=Path,required=True)
    p.add_argument("--until",default="game call 80 story 10600")
    p.add_argument("--timeout",type=int,default=160)
    a=p.parse_args()
    report=launch(a.exe.resolve(),a.data.resolve(),a.slot.resolve(),a.profile.resolve(),
                  a.output.resolve(),a.until,a.timeout)
    print(report["status"],report["until"],report["elapsed"])
