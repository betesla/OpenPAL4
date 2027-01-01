"""Require real hit, ground motion, airborne draw, placement and restoration."""
import argparse
import json
import math
from pathlib import Path
import re
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parents[2]/"dev"))
from player import Player,require,atomic
from visual import observe


def candidate(folder):
    return dict(root=str(folder.resolve()),digest=json.loads((folder/"apply.json").read_bytes())["lockSha256"])


def verify(args):
    root=args.out.resolve()
    root.mkdir(parents=True,exist_ok=False)
    p=Player(root,args.exe,args.data,args.slot,inspection=True)
    def logs():
        return (p.root/"logs/runtime.log").read_text("utf8",errors="replace")
    def record(name):
        shot=observe(p,root,False,{})
        capture={k:shot[k] for k in ("frame","scene","visual","image")}
        atomic(root/(name+".json"),capture)
        return capture
    try:
        p.start(candidate(args.packages/"exercise"))
        begin=observe(p,root,True,dict(when=dict(state=1,hud=True,waiting=False,camera=True),timeoutMs=90000))
        airborne=None
        for _ in range(90):
            p.send("resume",frames=4)
            text=logs()
            require("scene/control fallback" not in text and "scene/control disabled" not in text,
                    "control.provider","Controller or geometry failure",tail=text[-1000:])
            if "scene/control submitted" in text and not airborne and "scene/control landed" not in text:
                airborne=record("air")
            if "scene/control landed" in text:break
        lines=[line for line in logs().splitlines() if "scene/control " in line]
        atomic(root/"events.json",lines)
        text="\n".join(lines)
        def point(prefix):
            match=re.search(re.escape(prefix)+r"(\[[^\n\]]+\])",text)
            require(match is not None,"control.missing",prefix,tail=text[-1000:])
            return json.loads(match.group(1))
        require("scene/control hit=" in text and re.search(r"route nodes=[1-9]",text) and
                "scene/control reached" in text,"control.route","No actual ray and completed route",tail=text[-1000:])
        start=point("scene/control takeoff origin=")
        end=point("scene/control landed position=")
        require(math.dist(start,end)>1 and airborne is not None and "release reason=landed" in text,
                "control.pose","Expected displacement and submitted carrier",tail=text[-1000:])
        require(math.dist(begin["visual"]["actor"]["position"],start)>1,"control.motion","Actor did not walk")
        p.send("resume",frames=3)
        last=record("land")
        require(math.dist(end,last["visual"]["actor"]["position"])<2,
                "control.restore","Landing and grounded actor diverged")
        require(math.dist(airborne["visual"]["camera"]["eye"],last["visual"]["camera"]["eye"])>2,
                "control.camera","Missing flight camera handback")
        manual=candidate(args.packages/"manual")
        reply=p.send("apply",root=manual["root"],expectedGeneration=p.send("status")["generation"])
        require(reply["lockSha256"]==manual["digest"],"control.lock","Manual package was not activated")
        p.send("resume",frames=6)
        require("scene/control provider=example.control" in logs(),"control.manual","Manual controller not loaded")
        p.verify_inputs()
        print("ground ray, navigation, airborne proxy and landing verified:",start,end)
    finally:
        p.close()


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("packages","exe","data","slot","out"):parser.add_argument("--"+key,type=Path,required=True)
    verify(parser.parse_args())
