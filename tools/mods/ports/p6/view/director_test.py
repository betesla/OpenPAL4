"""Replay the installed signed reducers through the real headless host (no graphics)."""
import argparse
import json
from pathlib import Path
import subprocess


def run(root,host,inset):
    if not __debug__:raise RuntimeError("Run without -O")
    profile=json.loads((root/"profile.json").read_bytes())
    lock=json.loads((root/"profile.lock").read_bytes())
    records=[]
    with subprocess.Popen([host,"session",root/"library",root/"trust.json"],
                          stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
        def op(cmd,**fields):
            proc.stdin.write(json.dumps(dict(op=cmd,**fields)).encode()+b"\n")
            proc.stdin.flush()
            result=json.loads(proc.stdout.readline())
            if not result["ok"]:raise RuntimeError(str(result)[:900])
            return result["data"]

        def call(api,data):
            name="beifeng7p."+("first_person" if api=="camera.provider" else "swordflight")
            reply=op("service.json",api=api,owner=name,version="^1.0.0",handler="director",value=data)
            assert reply["provider"]==name
            value=reply["result"]
            records.append(dict(api=api,input=data,output=value))
            return value
        try:
            assert json.loads(proc.stdout.readline())["ok"]
            op("activate",request="presentation",profile=profile,lock=lock)
            a=dict(handle="a",role="1001",kind="player",slot=0,model="101",visible=True,position=[0,0,0])
            b=dict(handle="b",role="",kind="npc",slot=4,model="106",visible=True,position=[0,0,136])
            frame=dict(event="explore",actors=[a,b],elapsed=750,state=None,controller=0,manual=0,pitch=0,
                       fov=90,target=[0,57,136],forward=[0,0,1],action="",speaker="",blocked=False)
            first=call("camera.provider",frame)
            assert first["observer"]=="a" and ("viewport" in first)==inset
            toggle=call("camera.provider",dict(frame,state=first["state"],action="inset"))
            assert ("viewport" in toggle)!=inset
            alternate=call("camera.provider",dict(frame,event="story",action="cycle",speaker="106"))
            assert alternate["observer"]=="b" and "target" in alternate
            occluded=call("camera.provider",dict(frame,event="story",blocked=True,state={"inset":False}))
            assert occluded["viewport"]["target"]==[0,57,136]
            assert call("camera.provider",dict(frame,actors=[]))["yield"]
            battle=dict(event="battle",actors=[dict(a,kind="battle",slot=9),dict(b,kind="battle",slot=23),
                         dict(a,kind="battle",slot=49,position=[140,0,0])],
                        elapsed=4012,phase=3,acting=23,action="",health={"9":40,"23":66},hurt=[],state=None)
            acting=call("camera.provider",battle)
            assert acting["slot"]==23 and acting["target"]==[140,43,0]
            hit=call("camera.provider",dict(battle,state=acting["state"],health={"9":15,"23":66},
                     hurt=[dict(slot=9,before=40,after=15)]))
            assert hit["state"]["hit"]==[0,56,0]
            route=json.loads((root/"projects/beifeng7p.swordflight/content/route.json").read_bytes())
            for count in range(1,5):
                crew=[dict(slot=i,equipment="3501" if i==1 else "") for i in range(count)]
                start=dict(event="open",state=None,crew=crew,elapsed=0,progress=0,offsets=route["offsets"],
                           fast=False,rate=100,blades=2,seats=[2,0,0],clearance=0,destination="Q04")
                trip=call("travel.sample",start)
                assert sum(g["count"] for g in trip["groups"])==count and len(trip["poses"])==count
                if count>1:assert trip["groups"][0]["owner"]==1
                fast=call("travel.sample",dict(start,event="sample",state=trip["state"],elapsed=700,
                                               fast=True,progress=.5,ahead=150))
                assert fast["speed"]>trip["speed"] and fast["path"][1]>trip["path"][1]
                assert fast["poses"][0]["phase"]>trip["poses"][0]["phase"]
                state=fast["state"]
                for event in ("handoff","loading","release"):
                    state=call("travel.sample",dict(event=event,destination="Q04",state=state))["state"]
                assert state is None
            op("activate",request="off",profile=dict(base="pal4.base",enabled=[]))
        finally:
            proc.stdin.close()
    assert proc.returncode==0
    (root/"director.receipts.json").write_text(json.dumps(records,indent=2),"utf8")
    print(len(records),"signed provider responses checked")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--packages",required=True,type=Path)
    p.add_argument("--host",required=True,type=Path)
    p.add_argument("--inset",action="store_true")
    o=p.parse_args()
    run(o.packages,o.host,o.inset)
