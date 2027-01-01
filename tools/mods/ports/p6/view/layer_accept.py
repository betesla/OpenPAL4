"""Real engine checks: presentation tracks, signed generation swaps and single arrival."""
from accept import Player, MapSession, start, frame, require, trace, check, atomic, route, Path, argparse
import math
import re


def change(p,folder):
    candidate=start(folder)
    status=p.send("apply",root=candidate["root"],expectedGeneration=p.send("status")["generation"])
    require(status["lockSha256"]==candidate["digest"],"layer.lock","Incorrect generation")


def walk(o):
    out=o.out/"walk"
    out.mkdir()
    p=Player(out,o.exe,o.data,o.eye_slot,inspection=True)
    try:
        p.start(start(o.packages/"original"))
        args=dict(state=1,hud=True,waiting=False,camera=True)
        a=frame(p,out,**args)
        change(p,o.packages/"shoulder")
        b=frame(p,out,**args)
        change(p,o.packages/"walk")
        c=frame(p,out,**args)
        p.send("resume",frames=10)
        d=frame(p,out,**args)
        log=trace(p)
        require("camera/layer/shoulder joint=1001" in log and "camera/layer/shake joint=-1" in log and
                re.search(r"view/layers material outfit/layer/garnet draws=[1-9]",log) and
                "view/layers tint submitted" in log and "view/layers fallback" not in log,
                "layer.submission","Missing joint, additive camera or actual material callback")
        def eye(shot):return shot["visual"]["camera"]["eye"]
        require(math.dist(eye(a),eye(b))>1 and math.dist(eye(c),eye(d))>.001,
                "layer.static","Expected real eye motion")
        change(p,o.packages/"original")
        e=frame(p,out,**args)
        require(math.dist(eye(e),eye(d))>1,"layer.release","Camera not returned")
        if o.assembly:
            require("view/assembly bound outfit/slot/cuff_" in log and
                    "view/assembly bound outfit/slot/streamer_" in log and
                    "view/assembly submitted slot=" in log,"assembly.missing","Both owners must attach and submit")
            change(p,o.packages/"both")
            both=frame(p,out,**args)
            before=trace(p)
            change(p,o.packages/"cuff")
            cuff=frame(p,out,**args)
            tail=trace(p)[len(before):]
            require("view/assembly bound outfit/slot/cuff_" in tail and
                    "view/assembly bound outfit/slot/streamer_" not in tail and "view/assembly submitted slot=" in tail,
                    "assembly.retire","Remaining cuff must submit independently")
            atomic(out/"attachments.json",[both,cuff])
        atomic(out/"receipt.json",[a,b,c,d,e])
    finally:p.close()


def retire(o):
    out=o.out/"retire"
    p=MapSession(out,o,start(o.packages))
    try:
        p.send("status")
        p.check_display()
        frame(p,out,world="M13",ready=True,camera=True)
        air=frame(p,out,state=11,map=True,flying=True,waiting=True,destination=18)
        p.send("resume",frames=12)
        change(p,o.packages/"plain")
        arrival=frame(p,out,state=1,world="Q04",name="Q04C",map=False,ready=True,camera=True)
        log=trace(p)
        require("carrier=mesh" in log and log.count("view/modal release")==1 and "view/modal fallback" not in log,
                "layer.retire","Unexpected carrier or borrowed map lifetime")
        atomic(out/"receipt.json",dict(air=air,arrival=arrival))
    finally:p.close()
    check(p.root)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("exe","data","out","slot","eye-slot","packages"):
        p.add_argument("--"+name,type=Path,required=True)
    p.add_argument("--case",choices=["all","walk","flight","retire"],default="all")
    p.add_argument("--assembly",action="store_true")
    o=p.parse_args()
    o.directed=o.assembly
    o.out=o.out.resolve()
    o.out.mkdir(parents=True,exist_ok=False)
    if o.case in ("all","walk"):walk(o)
    if o.case in ("all","flight"):
        route(o)
        text=(o.out/"flight/dev/logs/runtime.log").read_text("utf8",errors="replace")
        require("carrier=mesh triangles=20" in text,"layer.mesh","No authored mesh")
        if o.assembly:
            require("view/modal track submit tangent=" in text and " parts=2 poses=1" in text,
                    "assembly.flight","No nonzero tangent submission or mismatched accessory/pose layers")
    if o.case in ("all","retire"):retire(o)
