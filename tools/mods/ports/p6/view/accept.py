"""Drive real game frames with the published mobile packages, not the P5 fixture."""
import argparse
import json
import math
from pathlib import Path
import re
import sys
from PIL import Image

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE.parents[1]),str(HERE.parents[2]/"dev")]
from flight import MapSession,check
from player import Player,atomic,require
from visual import observe


def frame(p,out,**when):
    shot=observe(p,out,True,dict(when=when,timeoutMs=90000))
    return {k:shot[k] for k in ("frame","scene","visual","image")}


def trace(p):
    return (p.root/"logs/runtime.log").read_text("utf8",errors="replace")


def start(root):
    root=root.resolve()
    return dict(root=str(root),digest=json.loads((root/"apply.json").read_bytes())["lockSha256"])


def eye(o):
    out=o.out/"observer"
    out.mkdir()
    p=Player(out,o.exe,o.data,o.eye_slot,inspection=True)
    try:
        status=p.start(start(o.packages))
        require(status["lock"]["resources"].get("view/observer")=="beifeng7p.first_person","eye.owner","Wrong observer")
        a=frame(p,out,state=1,hud=True,waiting=False,camera=True)
        b=frame(p,out,state=1,hud=True,waiting=False,camera=True)
        for shot in (a,b):
            cam=shot["visual"]["camera"]
            actor=shot["visual"]["actor"]
            require(math.isclose(cam["window"][0],1.,abs_tol=.001),"eye.fov","Expected default 90 degrees")
            dx,dy,dz=[v-f for v,f in zip(cam["eye"],actor["position"])]
            require(20<dy<200 and math.hypot(dx,dz)<26,"eye.attachment","Eye detached from the actor")
        log=trace(p)
        require(re.search(r"view/observer bind slot=\d+ bone=[1-9]\d* mask=[1-9]\d*/",log) and
                "view/observer mask submitted" in log and "view/observer fallback" not in log,
                "eye.mask","No confirmed original-draw masking")
        if o.directed:
            require("camera.provider beifeng7p.first_person observer=" in log and
                    "camera.provider fallback" not in log,"eye.provider","Missing or retired camera director")
        if o.inset=="on":
            require("viewport.request owner=beifeng7p.first_person actors=" in log,
                    "eye.inset","No render submission for the actor inset")
        if o.inset=="off":
            require("camera.provider inset=0" in log and "viewport.request owner=" not in log,
                    "eye.inset","Expected a declined (not absent) viewport request")
        if o.base:
            base=start(o.base)
            status=p.send("apply",root=base["root"],expectedGeneration=status["generation"])
            require(status["lockSha256"]==base["digest"],"eye.base","Unexpected restore profile")
            restored=frame(p,out,state=1,hud=True,waiting=False,camera=True)
            require(restored["visual"]["camera"]["window"]!=a["visual"]["camera"]["window"] and
                    "view/observer release" in trace(p),"eye.release","Lease not returned")
            atomic(out/"restore.json",restored)
        p.verify_inputs()
        atomic(out/"receipt.json",[a,b])
    finally:
        p.close()


def route(o):
    out=o.out/"flight"
    candidate=start(o.packages)
    p=MapSession(out,o,candidate)
    try:
        status=p.send("status")
        require(status["lockSha256"]==candidate["digest"],"flight.lock","Unexpected generation")
        require(status["lock"]["resources"].get("view/modal")=="beifeng7p.swordflight","flight.owner","Wrong map")
        p.check_display()
        begin=frame(p,out,world="M13",ready=True,camera=True)
        when=dict(state=11,map=True,flying=True,waiting=True,destination=18)
        air=frame(p,out,**when)
        require(air["visual"]["camera"] and air["visual"]["camera"]["source"]=="stage",
                "flight.fallback","The original map is still drawing")
        p.send("resume",frames=65)
        cruise=frame(p,out,**when)
        require(air["scene"]["marker"]!=cruise["scene"]["marker"] and
                air["scene"]["pending"]==cruise["scene"]["pending"] and
                air["visual"]["camera"]["eye"]!=cruise["visual"]["camera"]["eye"],
                "flight.position","Expected movement on one original token")
        with Image.open(cruise["image"]) as image:
            require(image.convert("RGB").getcolors(120) is None,"flight.blank","Not enough geometry")
        arrival=frame(p,out,state=1,world="Q04",name="Q04C",map=False,ready=True,camera=True)
        log=trace(p)
        if getattr(o,"directed",False):
            require(log.count("travel.sample provider=beifeng7p.swordflight")==1 and
                    log.count("travel.handoff arrived destination=Q04")==1 and
                    "travel.sample fallback" not in log and "travel.handoff rejected" not in log,
                    "flight.director","Expected one approved travel program and one native handoff")
        require("view/modal DEM 2049x1537 from=M13 to=Q04" in log and
                "view/modal carrier=" in log and " clip=C01 " in log and "view/modal fallback" not in log and
                log.count("view/modal release")==1,"flight.world","Original elevation field, gear, pose or release missing")
        atomic(out/"receipt.json",dict(start=begin,takeoff=air,cruise=cruise,arrival=arrival))
    finally:
        p.close()
    check(p.root)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("exe","data","out","slot","eye-slot","packages"):
        parser.add_argument("--"+name,type=Path,required=True)
    parser.add_argument("--base",type=Path)
    parser.add_argument("--directed",action="store_true")
    parser.add_argument("--inset",choices=("off","on"))
    parser.add_argument("--case",choices=["all","eye","flight"],default="all")
    opts=parser.parse_args()
    opts.out=opts.out.resolve()
    opts.out.mkdir(parents=True,exist_ok=False)
    if opts.case!="flight":eye(opts)
    if opts.case!="eye":route(opts)
