"""Offline save round trip using two real launchers and separate VK processes.
The 'mobile' profile simulates a reduced package set, never a hardware claim.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
from voyage import REPO, launch

ROUTES=REPO/"game/tests/routes"
PACKAGE=REPO/"tools/portable/pal4_data_package.py"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def transfer(launcher,source,dest):
    folder=dest/"export"
    folder.mkdir(parents=True)
    shutil.copyfile(source,folder/"0.dat")
    if source.with_suffix(".png").is_file():
        shutil.copyfile(source.with_suffix(".png"),folder/"0.png")
    archive=dest/"user.pal4save"
    imported=dest/"import"/"save"
    imported.parent.mkdir(parents=True)
    for argv in ([sys.executable,"-B",PACKAGE,"create-save",folder,archive],
                 [sys.executable,"-B",PACKAGE,"verify",archive],
                 [launcher,"--import-save",archive,imported]):
        subprocess.run(list(map(str,argv)),check=True)
    assert digest(imported/"0.dat")==digest(source)
    return imported/"0.dat"


def stages(a,source,steps):
    plan=json.loads((ROUTES/"vk_story_qingluan_taiping.json").read_bytes())
    variables={k:str(ROUTES/v) for k,v in plan["fixtures"].items()}
    for name in steps:
        spec=next(s for s in plan["steps"] if s["id"]==name)
        if name=="shichen-to-taiping":
            variables["cave_waypoints"]=str(ROUTES/"vk_story_fixtures/m01_cave_memory_near_waypoints.txt")
        route=[x.format_map(variables) for x in spec["args"]]
        # Full departure can exceed the short standalone fixture's limit on
        # a shared GPU. Keep the scripted inputs unchanged, not the deadline.
        timeout=max(spec["timeout_seconds"],a.timeout)
        route[route.index("--test-seconds")+1]=str(min(timeout-30,3600))
        route+=["--uncapped","--width",800,"--height",600]
        if "--test-combat-inputs" in route:
            route+=["--test-combat-seed",plan["seed"]]
            if name=="taiping-market-battle" and a.assist_market:
                print("diagnostic market battle: party HP lock, NOT a balance pass",flush=True)
                route+=["--test-combat-party-hp100","--test-combat-speed-10x"]
        if "export_slot" in spec:
            route+=["--test-export-slot",99]
            mark="test export saved slot=99"
        else:
            route+=["--test-save-point-slot",99]
            mark="SavePoint saved slot=99"
        output=a.output/name
        print("launching",name,flush=True)
        launch(a.exe,a.data,source,a.packages/"mobile",output,mark,timeout,
               route=route,seed=plan["seed"],finish=True)
        log=(output/"logs/runtime.log").read_text("utf-8",errors="replace")
        if "layer appearance=" not in log or "layer request=" in log:
            raise RuntimeError(f"{name}: reduced profile did not isolate the story")
        source=output/"private/save/99.dat"
        print(name,digest(source),flush=True)
    return source


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--timeout",type=int,default=3630)
    p.add_argument("--assist-market",action="store_true",
                   help="use the M03 diagnostic health policy at the market too (not a balance test)")
    for flag in ("exe","launcher","data","slot","packages","output"):
        p.add_argument("--"+flag,type=Path,required=True)
    p.add_argument("--steps",nargs="*",default=["shichen-to-taiping","taiping-market-battle",
             "m03-day-save","m03-lakeside","m03-hunt","m03-shouyang"])
    a=p.parse_args()
    a.output.mkdir(parents=True,exist_ok=False)
    original=digest(a.slot)
    reduced=transfer(a.launcher,a.slot,a.output/"to-reduced")
    after=stages(a,reduced,a.steps)
    restored=transfer(a.launcher,after,a.output/"to-full")
    assert original==digest(a.slot)
    print("restored",restored,digest(restored))
