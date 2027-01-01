"""Windows replay of the signed mobile package; always use an isolated --hidden test root."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import importlib.util
import json
from pathlib import Path
import struct
from threading import Event

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location("p5_wine",HERE.parents[1]/"p5/trial/verify.py")
wine=importlib.util.module_from_spec(spec)
spec.loader.exec_module(wine)
check=wine.check


def run(a):
    check(not a.output.is_relative_to(wine.REPO),"Choose an external directory")
    check(not a.isolate_gate or (a.expire and a.until=="room"),
          "Gate isolation is only for the stock timeout prerequisite; never the authored battle")
    original=wine.sha(a.slot)
    check(original==(wine.PARTIAL if a.expire else wine.WINE),"Unexpected wine checkpoint")
    game=a.output/"game"
    stop={"room":"content room shot=001","fight":"content encounter mounted id=2586",
          "fortune":"test story target reached story=61005 scene=M10/10"}[a.until]
    a.partial=a.early=False
    if not a.read:
        a.output.mkdir(parents=True,exist_ok=False)
        slot=a.slot
        if a.expire:
            data=bytearray(slot.read_bytes())
            check(struct.unpack_from("<I",data,1762)==(2156,),"unexpected timer")
            struct.pack_into("<I",data,1762,6)
            slot=a.output/"timer.dat"
            slot.write_bytes(data)
        route=wine.wine_route(a)
        route[route.index("--test-stop-story")+1]=61005
        route[route.index("--test-target-scene")+1]="M10/10"
        # By default both paths play unmodified combat. In a separate entry-only
        # test, stop at the first room shot, before the authored fight can begin.
        if not a.isolate_gate:
            route=[x for x in route if x not in ("--test-combat-low-monster-hp","--test-combat-restore-health")]
        if a.heal:
            route+=["--test-combat-heal-item",a.heal]
        done=Event()
        with ThreadPoolExecutor(max_workers=1) as pool:
            task=pool.submit(wine.press_wine_space,a,game,done)
            try:
                wine.launch(a.exe,a.data,slot,a.profile,game,stop,timeout=a.timeout,
                            env_extra={"PAL4_PC_LIVE_WAYPOINTS":"1"},route=route)
            finally:
                done.set()
                task.result()
    log=(game/"logs/runtime.log").read_text("utf8",errors="replace")
    check(wine.sha(a.slot)==original,"source slot changed")
    check(wine.sha(game/"private/save/0.dat")==wine.sha(a.output/"timer.dat" if a.expire else a.slot),
          "private slot changed")
    markers=["game call 203 story 61002 i:6"] if a.expire else [
        "EVF push world=M10 entry=void func7002()","game call 99 story 61002 i:3253 i:99 b:1"]
    markers+=["story node enter=story/nodes/trial entry=shiyi001","story checkpoint=threshold",
              "content room enter=","content room shot=001"]
    if a.until!="room":
        markers+=["content room actor=hero clip=J20","content room actor=red clip=C10",
                  "content room actor=guardian clip=Z01","content room actor=bow",
                  "content encounter mounted id=2586 template=2585"]
    if a.until=="fortune":
        markers+=["story node result=win","content room leave=","story checkpoint=retired",
                  "story node exit=story/nodes/trial mode=resume","game call 75 story 61003",
                  "story node enter=story/nodes/fortune","story node call=giArenaLoad",stop]
        check(log.count('op="dialogue"')==61,"wrong dialogue count")
        check(log.count("content room shot=")==46,"wrong camera count")
    pos=-1
    for marker in markers:
        check(log.find(marker,pos+1)>=0,"Missing or out of order: "+marker)
        pos=log.index(marker,pos+1)
    for bad in ("story node rejected","story node operation failed","fatal=","NewGame stopped:"):
        check(bad not in log,bad)
    if a.isolate_gate:
        check("content encounter mounted" not in log and "story node result=" not in log,
              "isolated gate cannot provide a combat result")
    print(json.dumps(dict(until=a.until,expire=a.expire,isolatedStockGate=a.isolate_gate,original=original,
                          lock=wine.sha(a.profile/"profile.lock"),accounted=len(markers))))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("exe","data","profile","slot","output"):
        p.add_argument("--"+name,type=lambda x:Path(x).resolve(),required=True)
    p.add_argument("--at",type=float,nargs=3,default=[-85,-3,-70])
    p.add_argument("--expire",action="store_true")
    p.add_argument("--isolate-gate",action="store_true",help="Weaken only the stock time-out battle for an entry-only check")
    p.add_argument("--heal",type=int)
    p.add_argument("--until",choices=("room","fight","fortune"),default="fortune")
    p.add_argument("--read",action="store_true")
    p.add_argument("--timeout",type=int,default=900)
    p.add_argument("--audio",default="null")
    run(p.parse_args())
