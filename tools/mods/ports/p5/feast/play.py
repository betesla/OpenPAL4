"""Run only on a newly built Windows VK player using a private M01 control save."""
import argparse
from pathlib import Path
import json
import re
import sys
import subprocess
from unittest.mock import patch
def check(condition,reason):
    if not condition:
        raise RuntimeError(reason)

sys.path.insert(0,str(Path(__file__).resolve().parents[3]/"dev"))
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/"combat"))
from player import Player,atomic
from evidence import snapshot


def play(args,n,case):
    root=args.root.resolve()/(case if case in ("audio","broken") else "test")
    receipt=json.loads((root/"verified.json").read_bytes())
    out=args.output.resolve()/(case+str(n))
    out.mkdir()
    p=Player(out,args.exe,args.data,args.fixture/"save/10.dat")
    clicks=[["npc",1],["seat",1],["prop",1],["cast",n],["reserve",1],["reserve",1]]
    if case=="cancel":
        clicks+=[["cancel",1],["confirm",1]]
    else:
        clicks+=[["confirm",1],["confirm",1],["tip",1],["tip",1]]
    if case=="audio":clicks+=[["pause",1],["seek",1100],["resume",1]]
    command=json.dumps(dict(key="scene/banquet",clicks=clicks))
    launch=subprocess.Popen
    def inject(*a,**kw):
        kw["env"]["PAL4_TEST_SCENE_INPUT"]=command
        if case=="audio":
            kw["env"]["SDL_AUDIODRIVER"]="dummy"
            argv=list(a[0])
            i=argv.index("--audio-backend")
            check(argv[i+1]=="null","unexpected audio configuration")
            del argv[i:i+2]
            atomic(out/"audio-launch.json",dict(args=list(map(str,argv)),SDL_AUDIODRIVER="dummy"))
            return launch(argv,*a[1:],**kw)
        return launch(*a,**kw)
    try:
        with patch.object(subprocess,"Popen",inject):
            state=p.start(dict(root=str(root),digest=receipt["lock"]))
        log=lambda:(p.root/"logs/runtime.log").read_text("utf8",errors="replace")
        images=[]
        for _ in range(90):
            lines=log()
            if "stage rejected:" in lines or "venue cancel held=" in lines:break
            if "venue started key=scene/banquet" in lines:
                if "stage exit key=scene/banquet t=4" in lines:break
                if len(images)<2:
                    images.append(snapshot(p,state,out/f"show{len(images)}.png"))
            state=p.send("resume",frames=8)
        lines=log()
        check("save loaded slot=0 scene=M01/1 leader=2" in lines,"not private M01 106 fixture")
        check(lines.count("venue reserve amount=")==1 and f"venue reserve amount={10*n} held={10*n}" in lines,"bad reservation")
        check("op=seat seat=1" in lines and "prop=1" in lines and "actor=host" in lines and
              "actor=sign" in lines,"NPC, seat or object not instantiated")
        commits=re.findall(r"venue commit owner=local.feastlive .*? amount=(\d+) before=(\d+) after=(\d+) base=(\d+)",lines)
        if case=="audio":
            for text in ("audio mixer opened rate=48000 channels=2","stage audio started key=scene/banquet source=speech",
                         "stage media marker state=intro","stage media marker state=finale",
                         "stage audio pause=1","stage audio seek accepted ms=1100","stage audio pause=0"):
                check(text in lines,text)
            stamped=[int(m) for m in re.findall(r"stage audio rendered key=scene/banquet ms=(\d+)",lines)]
            check(len(stamped)>=2 and stamped==sorted(stamped) and stamped[0]>=1100 and stamped[-1]>=4000,
                  "no proof of mixer-driven timeline")
        if case in ("normal","audio"):
            check("stage rejected:" not in lines and f"performers={n} " in lines,"failed show")
            check(len(images)>0 and f"stage exit key=scene/banquet t=4 removed={n+3}" in lines,"cleanup")
            check([[int(x) for x in row] for row in commits]==[[10*n,60,60-10*n,60],[10,60-10*n,50-10*n,60]],commits)
            samples=[line for line in lines.splitlines() if "stage sample key=scene/banquet" in line and "clip=dance" in line]
            check(any(line.count("clip=dance")==n for line in samples),"missing independent cast")
        else:
            check(not commits and "venue started" not in lines,"failed reservation charged")
            check(("venue cancel held=50" in lines) if case=="cancel" else
                  ("stage rejected: Scene ANM scene-assets/local.feastlive/cbg/clips/dance.anm" in lines and "venue abort released=50 held=0" in lines),"wrong rejection")
        p.verify_inputs()
        atomic(out/"proof.json",dict(display=p.check_display(),inputs=p.inputs,lock=receipt["lock"],
                                    images=images,case=case,n=n,commits=commits,clicks=clicks))
        print("PASS",case,n,commits,flush=True)
    finally:
        p.close()


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for field in ("root","output","fixture","exe","data"):
        parser.add_argument("--"+field,required=True,type=Path)
    parser.add_argument("--cases",nargs="+",default=["1","3","5","cancel","broken"],choices=["1","3","5","cancel","broken","audio"])
    args=parser.parse_args()
    args.output.mkdir(parents=True)
    for case in args.cases:
        play(args,int(case) if case.isdigit() else 5,"normal" if case.isdigit() else case)
