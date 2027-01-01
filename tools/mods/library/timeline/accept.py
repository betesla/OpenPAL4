"""Independent release gate, signed-service replay and live log checks (never starts the game)."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

OWNER="shizi.pal3_battle_demo"

def check(ok,reason):
    if not ok: raise ValueError(str(reason)[:640])

def replay(host,folder):
    read=lambda name:json.loads((folder/name).read_bytes())
    with subprocess.Popen([host,"session",folder/"library",folder/"trust.json"],
                          stdin=subprocess.PIPE,stdout=subprocess.PIPE) as p:
        def call(op,**kw):
            p.stdin.write(json.dumps(dict(op=op,**kw)).encode()+b"\n")
            p.stdin.flush()
            reply=json.loads(p.stdout.readline())
            check(reply["ok"],reply)
            return reply["data"]
        try:
            check(json.loads(p.stdout.readline())["ok"],"cannot start signed session")
            call("activate",request="director",profile=read("profile.json"),lock=read("profile.lock"))
            fixture=dict(roster=[dict(id=str(i),enemy=bool(i),role=2501 if i else 1001,name="unit",
                hp=1000,max=1000,mp=100,mana=100,qi=0,atk=10,speed=60,spirit=10,level=1,
                magic=[],arts=[],**{"def":20}) for i in range(2)],book={},escape=True,inactive=False)
            for key in (8,9,14,16,23,24):
                result=call("service.json",api="battle.director",handler="step",owner=OWNER,
                            version="^1.0.0",value=dict(state=fixture,key=key,dt=0))
                check(result["provider"]==OWNER,result)
                fixture=result["result"]["state"]
                check(any(row[5]==6 for row in result["result"]["labels"]),"no cancel")
            check(fixture["options"]["active"] and fixture["inspect"] and fixture["drawer"] and
                  fixture["options"]["speed"]==11 and not fixture["options"]["seats"] and
                  not fixture["options"]["dual"] and fixture["units"][1]["max"]==1350,"wrong menu state")
            print("signed controls: H, Shift, settings, ATB +0.1, seats and dual toggles")
            roster=[dict(id=str(i),enemy=i==4,role=role,name="unit",hp=10000,max=10000,
                         mp=1000,mana=1000,qi=100,atk=700,speed=160 if not i else 10,
                         level=60,spirit=500,magic=[],arts=[],**{"def":100})
                    for i,role in enumerate((1001,1002,1003,1004,2501))]
            state=dict(roster=roster,book={"tianhe":{"seat":"fire","casts":{}},
                                          "ziying":{"seat":"thunder","casts":{}}},
                       inactive=False,escape=True)
            def tick(key,dt=0):
                nonlocal state
                data=call("service.json",api="battle.director",handler="step",owner=OWNER,
                          version="^1.0.0",value=dict(state=state,key=key,dt=dt))
                check(data["provider"]==OWNER,data)
                frame=data["result"]
                state=frame["state"]
                return frame
            for _ in range(40):
                tick(-1,160)
                if state["focus"]>=0:break
            check(state["focus"]==0,"no player 1 turn")
            tick(14)
            check(set(range(30,39))<={row[5] for row in tick(29)["labels"]},"missing FX controls")
            for k in (30,33,14,12):tick(k)
            shot=tick(5)
            check(shot.get("camera")==[1100,-20,8,18] and
                  state["queued"][0]["asset"]=="HBCut","wrong light shot or first hit")
            sounds=lambda frame:sum(c["name"]=="HBWE076" for c in frame.get("cues",[]))
            for _ in range(4):check(not sounds(tick(-1,200)),"early sound")
            check(sounds(tick(-1,50))==1,"missing lead sound")
            impact=tick(-1,150)
            check(not sounds(impact) and impact["cue"]["name"]=="HBCut" and
                  impact["cue"]["style"]==[85,55] and impact["camera"]==[420,-20,8,18],
                  "missing impact or duplicate sound")
            print("signed FX: timed audio wrapper, camera pulse and particle request; not playback evidence")
            for mode in ("retreat","guard","auto"):
                roster=[dict(id=str(i),enemy=i>0,role=2501 if i else 1001,name="敌" if i else "天河",
                         hp=130 if i else 2000,max=130 if i else 2000,mp=70,mana=70,qi=5,defense=20,
                         atk=15 if i else 330,speed=10 if i else 110,level=10,spirit=66,magic=[],arts=[],
                         **{"def":20}) for i in range(3)]
                state=dict(roster=roster,inactive=mode=="auto",escape=True,book={})
                keys={"retreat":[4,5],"guard":[3,5],"auto":[]}[mode]
                key=-1
                for n in range(350):
                    data=call("service.json",api="battle.director",handler="step",owner=OWNER,
                              version="^1.0.0",value=dict(state=state,key=key,dt=160))
                    check(data["provider"]==OWNER,data)
                    frame=data["result"]
                    if "finish" in frame:
                        result=frame["finish"]
                        check(not keys and result["outcome"]==(3 if mode=="retreat" else 1),result)
                        check(result["values"][1][0]==(130 if mode=="retreat" else 0),result)
                        print(mode,result["turns"],result["outcome"])
                        break
                    state=frame["state"]
                    check(len(json.dumps(state,ensure_ascii=False).encode())<=49152,"over budget")
                    check(any(row[5]==6 for row in frame["labels"]),"lost return button")
                    check(all(0<len(row[0].encode())<=240 for row in frame["labels"]),"oversize label")
                    key=-1
                    if state["focus"]>=0:
                        key=keys.pop(0) if keys else 5
                else: raise ValueError("battle stalled: "+mode)
        finally:
            p.stdin.close()

def evidence(path,case,events,cue,motion,spend,fx=False):
    text=path.read_text("utf8",errors="replace")
    if case=="off":
        check("battle.director " not in text,"director leaked into stock")
        print("no director in supplied log; independently confirm stock battle on screen")
        return
    opened="battle.director open owner="+OWNER+" "
    check(opened in text,"no live roster")
    prefix,trace=text.rsplit(opened,1)
    check(re.search(r"battle\.director catalogue goods=\d+ stunts=\d+ ai=[1-9]\d*",prefix[-2000:]),
          "no director inventory/AI bridge")
    check(re.match(r"allies=[1-9]\d* enemies=[1-9]\d*",trace),"invalid roster")
    check(not re.search(r"battle.framework rollback|battle.director (missing effect|effect rejected|cleanup)",trace),
          "rollback or lost visual effect")
    for event in events:check(re.search(r"battle\.director event [^\r\n]*"+re.escape(event),trace),"missing "+event)
    if cue:check(re.search(r"battle\.director effect \w+ actor=\d+ id=-?\d+",trace),"no actor playback")
    if motion:check(re.search(r"battle\.director motion target=\d+ clip="+re.escape(motion)+r" hold=",trace),
                    "no motion "+motion)
    if fx:
        # First actor, light shot, default shake/quality, softening on, 150ms lead.
        tags=("pulse ms=1100 yaw10=-20 back=8 shake=18","effect HBWE076 actor=",
              "pulse ms=420 yaw10=-20 back=8 shake=18","particles HBCut density=85 opacity=55",
              "effect HBCut actor=")
        remaining=trace.split("battle.director commit",1)[0]
        for marker in tags:
            rest=remaining.partition("battle.director "+marker)
            check(rest[1],"no ordered FX marker: "+marker)
            remaining=rest[2]
        print("live FX requests accepted; confirm camera/particle visuals and audible playback separately")
    if spend:
        check("battle.director reserve ["+str(spend)+"," in trace,"missing payment reservation")
        check(("battle.director paid " in trace)==(case in ("victory","defeat")),"payment boundary mismatch")
    commit=re.findall(r"battle\.director commit turns=([1-9]\d*) rating=\d result=(\d)",trace)
    if case=="cancel":
        check(not commit and "battle.framework cancel" in trace,"cancel not isolated")
    else:
        check(len(commit)==1 and commit[0][1]=={"victory":"1","defeat":"2","escape":"3"}[case],commit)
    print(case,"log passed",commit)

def audit(path,library):
    sys.path.insert(0,str(library))
    from timeline.verify_source import edition
    from timeline.restore import verify,supported
    release=json.loads((library/"sources.json").read_bytes())["entries"]
    _,root,_=edition(path,release)
    raw=(path/"upstream.json").read_bytes()
    sig=(path/"upstream.sig").read_bytes()
    try: verify(release[OWNER],raw+b" ",sig)
    except Exception: pass
    else: raise ValueError("tampered author manifest accepted")
    check(not any(supported("gamedata/"+n) for n in ("Effect/midi.wav","PALActor/101/a.dll","Music/1.mp3")),
          "unexpected archive class")
    import hashlib
    def blocks(desc,corrupt=False):
        for digest in desc["chunks"]:
            data=(path/"store"/digest).read_bytes()
            if corrupt:data=data+b"\x00"
            check(hashlib.sha256(data).hexdigest()==digest,"wrong content block")
            yield len(data)
    files=json.loads((root/"mod.json").read_bytes())["resources"]
    tested=False
    for k,v in files.items():
        if k.startswith("stream/"):
            desc=json.loads((root/v).read_bytes())
            check(sum(blocks(desc))==desc["size"],k)
            if not tested:
                try:sum(blocks(desc,True))
                except ValueError:tested=True
    check(tested,"tamper check absent")
    print("credit, pinned project, blocks and mutation gate passed")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    group=p.add_mutually_exclusive_group(required=True)
    group.add_argument("--log",type=Path)
    group.add_argument("--profile",type=Path)
    group.add_argument("--audit",type=Path)
    p.add_argument("--host",type=Path)
    p.add_argument("--library",type=Path,default=Path(__file__).resolve().parent.parent)
    p.add_argument("--case",choices=["victory","cancel","defeat","escape","off"],default="victory")
    p.add_argument("--event",action="append",default=[])
    p.add_argument("--cue",action="store_true")
    p.add_argument("--fx",action="store_true")
    p.add_argument("--motion")
    p.add_argument("--spend",type=int)
    a=p.parse_args()
    if a.fx and (not a.log or a.case=="off"):p.error("--fx requires --log and a live director case")
    if a.log:evidence(a.log,a.case,a.event,a.cue,a.motion,a.spend,a.fx)
    elif a.audit:audit(a.audit,a.library)
    elif a.host:replay(a.host,a.profile)
    else:p.error("--profile requires --host")
