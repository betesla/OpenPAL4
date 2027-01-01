"""Native VK package, scene plan and guest-session checks. Does not launch a game."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys

import numpy as np

from port import DREAM, FEAST, STAGE, write

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from signed_assets import signed_assets


def check(value, details="check failed"):
    if not value:
        raise ValueError(details)


def validate_tracks(raw, duration):
    # Match the native original_animation.cpp constraints, and additionally
    # reject broken/branching predecessor chains instead of inferring new bones.
    keys = np.frombuffer(raw,dtype=[("time","<f4"),("quat","<f4",4),("pos","<f4",3),("prev","<i4")],offset=32)
    prev = keys["prev"]
    time = keys["time"]
    check(np.isfinite(time).all() and np.isfinite(keys["pos"]).all())
    check(np.all(np.abs((keys["quat"]**2).sum(axis=1)-1)<.01))
    # Mirror hAnimFrameRead's truncation toward zero and getNumNodes'
    # first back-reference to key zero. The portable reader also accepts -1,
    # but librw treats it as a pointer to key zero rather than a null sentinel.
    native_prev = np.trunc(prev.astype(np.float64)/36).astype(np.int32)
    first_ref = np.flatnonzero(native_prev==0)
    check(first_ref.size and first_ref[0]==172,"native ANM node count differs")
    check(np.all(prev[:172]==-36) and np.all(time[:172]==0))
    check(np.all(prev[172:]>=0) and np.all(prev[172:]%36==0))
    links = prev[172:]//36
    check(np.all(links<np.arange(172,len(keys))) and np.all(time[links]<time[172:]))
    successors = np.bincount(links,minlength=len(keys))
    check(successors.max()==1 and np.all(np.abs(time[successors==0]-duration)<=.001))


def verify(host,root):
    lib = root/"library"
    trust = root/"trust.json"
    profile = json.loads((root/"profile.json").read_bytes())
    plan = json.loads(subprocess.check_output([host,"plan",lib,trust,root/"profile.json"]))
    check(plan["ok"])
    lock = plan["data"]["lock"]
    write(root/"lock.json",lock)
    receipt = json.loads((root/"stage.json").read_bytes())
    tracks = receipt["tracks"]
    check(len(tracks)==5)
    stage = signed_assets(lib,lock,STAGE)
    dream = signed_assets(lib,lock,DREAM)
    prefix = "vfs/scene-assets/"+STAGE+"/dml/"
    check(not any(k.startswith("actors/") for k in stage),"Private stage must not replace any stock actor")
    check(all(lock["resources"][k]==STAGE for k in stage))
    originals = receipt["inputs"][1]["members"]
    for name in ("DML.dff","DML_1.png","DML_2.png","DML_3.png","DML_4.png"):
        member = prefix+("model.dff" if name.endswith(".dff") else "textures/"+name.lower())
        check(hashlib.sha256(stage[member]).hexdigest()==originals["gamedata/PALActor/DML/"+name])
    costume = [p for p in profile["enabled"] if p.startswith("local.lm107_")]
    if costume:
        check(len(costume)==4)
        check(lock["resources"]["actors/palactor/106/106.dff"]=="local.lm107_106")
        check(sum(owner in costume for owner in lock["resources"].values())==122)
    if receipt["testMap"]:
        test = json.loads(stage["scene/assetcheck"])
        check(test["autoStart"] and test["map"]==receipt["testMap"])
        check([c["clip"] for c in test["actors"][0]["clips"]]==[t["clip"] for t in tracks])
    else:
        check("scene/assetcheck" not in stage)
    for i,row in enumerate(tracks):
        key = prefix+"clips/"+row["clip"]+".anm"
        actor = json.loads(stage[f"scene/feast{i}"])["actors"][0]
        check(actor["model"]=="asset:dml" and actor["clips"][0]["clip"]==row["clip"])
        raw = stage[key]
        check(hashlib.sha256(raw).hexdigest()==row["anm"])
        tag,size,_,_,_,n,_,duration = struct.unpack_from("<7If",raw)
        check(tag==27 and len(raw)==32+36*n==12+size and abs(row["duration"]-duration)<.0001)
        validate_tracks(raw,duration)
    with subprocess.Popen([host,"session",lib,trust],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
        def send(op,negative=False,**kw):
            proc.stdin.write(json.dumps(dict(op=op,**kw)).encode()+b"\n")
            proc.stdin.flush()
            msg = json.loads(proc.stdout.readline())
            check(msg["ok"]!=negative,str(msg)[:520])
            return msg.get("data",{})
        def call(api,command,negative=False,**args):
            result = send("service.json",negative,api=api,version="^1.0.0",
                          handler="trial" if api==DREAM else "feast",value=dict(op=command,**args))
            if not negative:
                check(not result.get("fallback"),str(result)[:400])
                return result["result"]
        try:
            check(json.loads(proc.stdout.readline())["data"]["protocol"]==1)
            send("activate",profile=profile,request="start",lock=lock)
            call(DREAM,"enter",True,jars=98,leader=2)
            seen = set()
            for full in (True,False):
                line = call(DREAM,"enter",jars=99 if full else 98,leader=2,winePassed=not full)
                count = rooms = battles = 0
                while line["type"]=="line":
                    count += 1
                    if count==4:
                        check(("酒交齐了" in line["text"])==full)
                    check(lock["resources"][line["voice"]]==DREAM)
                    handle = send("resource",key=line["voice"])
                    check(handle["source"]==DREAM and len(dream[line["voice"]])>1000)
                    seen.add(line["voice"])
                    then = line.get("then",{})
                    if "arena" in then:
                        check(then["arena"]==["Q03","TD09","TD09",False])
                        rooms += 1
                    if "battle" in then:
                        battles += 1
                        check(then["team"]==[0] and then["monster"]==2586)
                        check(then["rows"][0][2]["2586"][1]["CA_MAX_HP"]==3600)
                        call(DREAM,"next",True)
                        line = call(DREAM,"battle",victory=full)
                    else:
                        line = call(DREAM,"next")
                check(rooms==battles==1)
                if full:
                    check(count==61 and line["type"]=="return" and line["leader"]==2 and line["global_mvar"]==61003)
                else:
                    check(count==58 and line=={"type":"gameOver"})
            check(len(seen)==62)
            cast = call(FEAST,"roster")
            check(len(cast)==160 and cast[1]["name"]=="柳梦璃" and cast[1]["price"]==1000)
            first = call(FEAST,"draw",seed=71)["line"]
            check(len({cast[k-1]["family"] for k in first})==6)
            call(FEAST,"toggle",id=first[1])
            row = call(FEAST,"draw",seed=72)["line"]
            check(row[1]==first[1] and len(set(first)&set(row))==1)
            for i in (0,2,3,4):
                pick = call(FEAST,"toggle",id=row[i])
            call(FEAST,"toggle",True,id=row[5])
            cost = sum(cast[i-1]["price"] for i in row[:5])
            check(pick["cost"]==cost and call(FEAST,"play",gold=cost-1,song=4)["insufficient"])
            result = call(FEAST,"play",gold=cost,song=4)
            check(result["debit"]==cost and len(result["formation"])==5)
            call(FEAST,"play",True,gold=cost,song=4)
            check(call(FEAST,"tip",gold=9)["insufficient"])
            check(call(FEAST,"tip",gold=10)["debit"]==10)
            call(FEAST,"leave")
            for i in range(5):
                for op in ("play","stop"):
                    check(send("ui.action",owner=STAGE,handler=op+str(i),value=0)["result"]==0)
            old = send("resource",key=prefix+"model.dff")
            check(old["source"]==STAGE)
            send("activate",request="disable",profile={"base":"pal4.base","enabled":costume})
            send("resource",True,key=prefix+"model.dff")
            send("read",True,handle=old)
            if costume:
                check(send("resource",key="actors/palactor/106/106.dff")["source"]=="local.lm107_106")
            send("read",True,handle=handle)
            call(FEAST,"roster",True)
            call(DREAM,"next",True)
            send("ui.action",True,owner=STAGE,handler="play0",value=0)
        finally:
            proc.stdin.close()
    check(proc.returncode==0)
    report = dict(voices=len(seen),cast=len(cast),fiveCost=cost,tracks=tracks,actions=10,
                  offline=profile["enabled"],outfit=costume,lockSha256=plan["data"]["lockSha256"],gameplayTested=False)
    write(root/"verified.json",report)
    print("PASS: two wine routes, 62 voice references, 160 actors, 5 ANM, 10 actions, disable")


if __name__=="__main__":
    verify(sys.argv[1],Path(sys.argv[2]))
