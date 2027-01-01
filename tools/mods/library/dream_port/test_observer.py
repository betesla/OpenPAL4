"""Run the converted first-person source in Node 24 without signing or launching a player."""
import argparse
import json
import subprocess
from pathlib import Path

from prepare import IDS,P8,members,sha,transform_director
from observer import upgrade_observer

def load(archive):
    if sha(archive.read_bytes())!=P8[IDS[1]][1]:
        raise ValueError("expected the original P8 signed VK archive, not an edited project")
    return members(archive)["src/main.ts"].decode("utf8")

def frames():
    def actor(h,kind,model,slot,role="",visible=True):
        return dict(handle=h,kind=kind,model=model,role=role,visible=visible,slot=slot,position=[slot*30,0,50])
    a=actor("adult","player","101",0,"1001")
    b=actor("b","player","103",1,"1002")
    c=actor("c","player","106",2,"1003")
    d=actor("d","player","105",3,"1004")
    child=actor("young","npc","236",6)
    sword=actor("practice","npc","236J01",7)
    father=actor("father","npc","223",9)
    clone=actor("standin","npc","101J02",10)
    obs=dict(schema=1,speaker=None,camera=dict(source="game-camera.pose.target",position=[0,60,640]))
    def make(actors,want,pin,cycle=False,control=0,event="story",observation=obs):
        return dict(event=event,actors=actors,action="cycle" if cycle else "",controller=control,
                    pitch=0,fov=90,manual=0,elapsed=5000,forward=[0,0,1],dialogueObservation=observation),want,pin
    yield make([a,b,child],"adult","1001",event="explore")
    yield make([a,father,sword],"practice","1001")
    yield make([a,b,child,sword],"practice","1001",True)
    yield make([a,b,child],"young","1001",True)
    yield make([a,b,child],None,"1001",observation=None)
    yield make([a,b,{**child,"visible":False}],"adult","1001")
    yield make([b,clone],"standin","1001",control=1)
    yield make([b,clone,{**a,"visible":False}],"standin","1001")
    yield make([b,clone,{**clone,"handle":"another"}],"standin","1001")
    yield make([b,clone,a],"adult","1001",control=1)
    yield make([d,c,clone,a,b],"b","1002",True)
    yield make([d,c,a,b,clone],"c","1003",True)
    yield make([c,a,d,b],"d","1004",True)
    yield make([b,d,c,a],"adult","1001",True)
    yield make([b],"b","1001",control=1)
    yield make([a,c],"adult","1001",control=2)
    yield make([c],"c","1003",control=2,event="explore")
    yield make([child,c],"young","1003",True)
    yield make([c,a],"c","1003")
    yield make([actor("double","npc","107T",7)],"double","1003")
    for bad in ("223","236J02","236J010","236T","107X","1010","108",""):
        yield make([{**child,"model":bad}],None,"1003")
    yield make([{**child,"kind":"guest"},{**a,"role":"1005"}],None,"1003")
    yield make([child],None,None,event="explore")
    yield make([a,b],"adult","1001",True,event="explore")

def evaluate(source,requests):
    tail="""
let state:any=null;
for (const frame of """+json.dumps(requests)+"""){
    const reply=director({...frame,state});
    state=reply.state;
    console.log(JSON.stringify(reply));
}
"""
    out=subprocess.check_output(["node","--input-type=commonjs-typescript"],
                                input=(source+tail).encode("utf8"),timeout=20)
    return [json.loads(line) for line in out.splitlines()]

def verify(source,previous=None):
    upgraded=transform_director(source)
    if upgraded!=transform_director(source.replace("\r\n","\n").replace("\n","\r\n")):
        raise AssertionError("newline-dependent upgrade")
    for bad in ("",upgraded,source.replace("||matching[0]","||roles[1]")):
        try:upgrade_observer(bad)
        except ValueError:continue
        raise AssertionError("unsafe legacy conversion")
    cases=list(frames())
    got=evaluate(upgraded,[x[0] for x in cases])
    for i,((frame,want,pin),item) in enumerate(zip(cases,got,strict=True)):
        if (item.get("observer")!=want or bool(item.get("yield"))!=(want is None)
            or item["state"]["role"]!=pin or
            (frame["event"]=="story" and want and item["target"]!=[0,60,640])):
            raise AssertionError((i,frame,want,pin,item))
    if not got[-1].get("reset"):raise AssertionError("PageDown in exploration")
    if previous is not None:
        # Read only the old TS fragment from a locally approved G14 archive,
        # not arbitrary JS supplied on the command line.
        if sha(previous.read_bytes())!="1e26bb8e2845d719a9819c3f93ff96f66975468ff054dda328e887a2235d2d72":
            raise ValueError("unrecognized historical VK 0.5.2 archive")
        old=members(previous)["src/main.ts"].decode("utf8")
        baseline=evaluate(old,[x[0] for x in cases[:4]])
        if [x.get("observer") for x in baseline]!=["adult","adult","b","adult"]:
            raise AssertionError("baseline child-selection defect not reproduced")
        print("0.5.2 -> candidate:",[(x["observer"],y["observer"]) for x,y in zip(baseline,got[:4])])
    return len(got)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--p8",type=Path,required=True)
    parser.add_argument("--previous",type=Path,help="optional pinned G14 0.5.2 p4mod")
    a=parser.parse_args()
    print("PASS: observer decisions",verify(load(a.p8/"library"/(IDS[1]+".p4mod")),a.previous))
