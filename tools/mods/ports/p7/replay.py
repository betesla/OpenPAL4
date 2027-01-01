"""Drive real VK branches with a frozen player. Signed packs and saves are caller inputs."""
from pathlib import Path
from unittest.mock import patch
import argparse
import hashlib
import json
import re
import subprocess
import sys

TOOLS = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(TOOLS/"dev"), str(TOOLS/"combat")]
from player import Player, atomic
from evidence import snapshot

# (UI slot, minimum ms on *current* stage). Never seek or accelerate
# audio to satisfy a check. P7's original batch paths remain unchanged.
TIMED = {
    "festival8": [(0,0),(0,0),(13,0),(13,3700),(2,7400),(0,14000),(7,15600),(0,16400),
                  (14,1050),(14,2700),(1,3900),(2,7800),(2,8900),(15,1000)],
    "trio8": [(0,0),(3,900),(3,2500),(0,3400),(1,800),(0,3400)],
}
CASES = {
    "festival8": ("scene/banquet",TIMED["festival8"]),
    "trio8": ("scene/trio",TIMED["trio8"]),
    "festival": ("scene/banquet", [0,1,0,2,0,7,0]),
    "trio": ("scene/trio", [0,0,1]),
    "checkout": ("scene/checkout", [0,1,1]),
    "interrupt": ("scene/checkout", [0,1,1]),
    "retry": ("scene/checkout", [0,1,1]),
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def capture_timed(player, a, key):
    # Use observations from the previous submitted frame. Capture often for
    # short transitions, sparsely during the queue's long walk down the stairs.
    phases = ({
        3:("drink",900,2700),4:("line",4600,6100),5:("arrival",1900,6500),
        6:("selected",14700,15500),7:("quote",15610,16380),
        9:("music",1370,2600),10:("seat",2950,3800),11:("coins",4700,6200)
    } if a.case=="festival8" else {
        1:("preview",110,840),2:("focus",1750,2420),3:("reset",2550,3350),
        5:("burst",480,2100)
    })
    shots={}
    path=player.root/"logs/runtime.log"
    step=5
    for _ in range(260):
        state=player.send("resume",frames=step)
        log=path.read_text("utf8",errors="replace")
        if "stage rejected" in log:raise ValueError(log[-1800:])
        observations=re.findall(r"scene probe completed=(\d+) ms=(\d+) hits=(\d+) submitted=(\d+)",log)
        if not observations:continue
        index,ms,hits,submitted=map(int,observations[-1])
        if log.count("director "+key+" event=choice")==len(TIMED[a.case]):
            shots["exit"]=snapshot(player,state,a.out/"exit.png")
            break
        step=42 if a.case=="festival8" and index==5 and ms<12500 else 8
        if index not in phases:continue
        name,start,end=phases[index]
        if name in shots or not start<=ms<end:continue
        if name in ("coins","line","burst") and not submitted:continue
        shots[name]=dict(snapshot(player,state,a.out/(name+".png")),ms=ms,hits=hits,submitted=submitted)
    missing={v[0] for v in phases.values()}|{"exit"}
    missing.difference_update(shots)
    if missing:raise ValueError(f"Missing timed VK frames: {sorted(missing)}")
    if len({s["sha256"] for s in shots.values()})<4:raise ValueError("stale images")
    return list(shots.values())


def check_timed(case, key, log):
    pairs=[int(i) for i in re.findall(r"director "+key+r" event=choice button=(\d+)",log)]
    if case=="festival8":
        if pairs!=[slot for slot,_ in TIMED[case]]:raise ValueError(pairs)
        z=[float(v) for v in re.findall(r"scene probe completed=6 [^\n]*? slot0=(-?[\d.]+)",log)]
        if not z or not any(abs(v+89)<.1 for v in z) or not any(abs(v+57)<.1 for v in z) or not any(-88.9<v<-57.1 for v in z):
            raise ValueError("Missing projected start, midpoint or held pose: "+str(z))
        rows=[tuple(map(int,r)) for r in re.findall(
            r"venue commit owner=local.feast operation=banquet:(?:song2|tip) receipt=\S+ amount=(\d+) before=(\d+) after=(\d+) base=(\d+)",log)]
        if len(rows)!=2:raise ValueError(rows)
        song,tip=rows
        if not (10<=song[0]<=1000 and song[1]-song[0]==song[2] and
                tip==(10,song[2],song[2]-10,song[3]) and song[1]==song[3]):
            raise ValueError("ledger or source money drift: "+str(rows))
    elif pairs!=[100,105,105,103,102,104]:
        raise ValueError(pairs)
    if "stage audio rendered key="+key not in log:raise ValueError("no mixer clock")
    if log.count("stage exit key="+key)!=log.count("stage enter key="+key):
        raise ValueError("stage survived exit")
    added=list(map(int,re.findall("stage enter key="+key+r" .*?actors=(\d+)",log)))
    removed=list(map(int,re.findall("stage exit key="+key+r" .*?removed=(\d+)",log)))
    if not added or added!=removed:raise ValueError((added,removed))


def play(a):
    a.out.mkdir(parents=True)
    key, clicks = CASES[a.case]
    expected = sha(a.exe), sha(a.slot)
    player = Player(a.out,a.exe,a.data,a.slot,inspection=True)
    launch = subprocess.Popen

    def configure(argv, **kw):
        scenario=(dict(key=key,timed=True,clicks=[["choice",i,t] for i,t in clicks])
                  if a.case in TIMED else dict(key=key,clicks=[["choice",i] for i in clicks]))
        kw["env"].update(PAL4_TEST_SCENE_INPUT=json.dumps(scenario),
                         SDL_AUDIODRIVER="dummy")
        argv = list(argv)
        i = argv.index("--audio-backend")
        del argv[i:i+2]
        return launch(argv,**kw)

    try:
        lock = json.loads((a.profile/"apply.json").read_bytes())["lockSha256"]
        with patch.object(subprocess, "Popen", configure):
            state = player.start(dict(root=str(a.profile),digest=lock))
        if hasattr(a,"candidate"):
            from project import ProjectError
            g = state["generation"]
            try:
                player.send("apply",root=str(a.candidate),expectedGeneration=g+1)
            except ProjectError as error:
                if error.diagnostic["code"] != "generation.stale": raise
            else:
                raise ValueError("accepted a stale request")
            plan = player.send("reload.plan",root=str(a.candidate),expectedGeneration=g)
            if not plan["hot"] or plan["digest"]!=a.new_lock or player.send("status")["lockSha256"]!=lock:
                raise ValueError(plan)
            state = player.send("apply",root=str(a.candidate),expectedGeneration=g)
            lock = state["lockSha256"]
            if lock!=a.new_lock or state["generation"]!=g+1:
                raise ValueError("hot reload generation")
        if a.case == "interrupt":
            # Terminate *this* preview only, as soon as its recovery snapshot carries the
            # receipt. No normal shutdown or additional resume command is allowed.
            import time
            from concurrent.futures import ThreadPoolExecutor
            from project import ProjectError
            recovery = player.root/"private/.resume/save/0.dat"
            deadline = time.monotonic() + 60
            with ThreadPoolExecutor(max_workers=1) as pool:
                task = pool.submit(player.send,"resume",frames=210)
                while not task.done() and time.monotonic() < deadline:
                    try:
                        if b"ticket.checkout:once" in recovery.read_bytes():
                            player.process.kill()
                            player.process.wait(timeout=15)
                            break
                    except (FileNotFoundError, PermissionError):
                        pass
                    time.sleep(.002)
                else:
                    raise ValueError("No observable payment before the next pause")
                try:
                    task.result()
                except ProjectError as error:
                    if error.diagnostic["code"] != "player.exited": raise
                else:
                    raise ValueError("preview already paused before interruption")
            player.verify_inputs()
            print("PASS terminated on published receipt",sha(recovery),flush=True)
            return
        shots = capture_timed(player,a,key) if a.case in TIMED else []
        for n in (() if a.case in TIMED else (18,60,120,210)):
            if n>state["frame"]:
                state = player.send("resume",frames=n-state["frame"])
            shots.append(snapshot(player,state,a.out/f"frame{n}.png"))
        player.verify_inputs()
        log = (player.root/"logs/runtime.log").read_text("utf8",errors="replace")
        rows = [line for line in log.splitlines() if any(s in line for s in
                ("stage audio","stage rejected","director ","venue ","transaction ","payment ","recovery "))]
        atomic(a.out/"observed.json", dict(exe=expected[0],slot=expected[1],lock=lock,shots=shots,events=rows))
        print(*rows[-18:],sep="\n")
        if hasattr(a,"candidate") and "amount=17 before=60 after=43 base=60" not in log:
            raise ValueError("candidate price not used")
        if "stage rejected" in log or log.count("director "+key+" event=choice") < len(clicks):
            raise ValueError("incomplete director trace")
        if a.case in {"festival","trio"} and "stage audio started" not in log:
            raise ValueError("audio did not start")
        if a.case in TIMED:check_timed(a.case,key,log)
        if log.count("venue commit owner=") != (2 if a.case=="festival8" else int(a.case in {"festival","checkout"})):
            raise ValueError("incorrect ledger commits")
        if expected != (sha(a.exe), sha(a.slot)):
            raise ValueError("frozen binary or source slot changed")
    finally:
        player.close()


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for k in ("exe","data","slot","profile","out"):
        parser.add_argument("--"+k,type=lambda v:Path(v).resolve(),required=True)
    parser.add_argument("--case",choices=CASES,required=True)
    play(parser.parse_args())
