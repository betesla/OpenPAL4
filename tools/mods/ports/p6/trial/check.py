"""Offline reproducibility and graph checks. Does not launch a player or change the package."""
from argparse import ArgumentParser
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
from trial import ID
from package import run


def require(ok,message):
    if not ok:
        raise ValueError(message)


def walk(node,count,result):
    steps=node["steps"]
    labels={s["name"]:i for i,s in enumerate(steps) if s["op"] in ("label","checkpoint")}
    pos=0
    history=[]
    while pos<len(steps):
        step=steps[pos]
        history.append(step)
        op=step["op"]
        if op in ("resume","original"):
            return history
        target=None
        if op=="jump":
            target=step["to"]
        if op=="branch":
            require(step["if"]=={"global":2,"cmp":"ge","value":99},"wrong timer predicate")
            target=step["yes" if count>=99 else "no"]
        if op=="battle":
            require(step.get("participants",step.get("party"))==[1001] and step["gameOver"] and step["world"]=="M04",
                    "not the original solo encounter")
            target=step[result]
        nxt=labels[target] if target else pos+1
        require(nxt>pos,"back edge")
        pos=nxt
    raise ValueError("missing terminator")


def verify(folder,host=None):
    package=folder/"library"/(ID+".p4mod")
    raw=package.read_bytes()
    count,=struct.unpack_from("<I",raw,8)
    require(raw[:8]==b"P4MOD1\r\n" and 0<count<=4096,"bad package header")
    members={}
    pos=12
    for _ in range(count):
        length,size=struct.unpack_from("<II",raw,pos)
        pos+=8
        name=raw[pos:pos+length].decode("ascii")
        pos+=length
        require(name not in members and pos+size<=len(raw)-64,"bad member boundary")
        members[name]=raw[pos:pos+size]
        pos+=size
    require(pos==len(raw)-64,"bad package boundary")
    mod=json.loads(members["mod.json"])
    require(mod["id"]==ID and mod["version"] in ("0.1.6","0.2.0"),"unexpected work")
    files={key:members[name] for key,name in mod["resources"].items()}
    node=json.loads(files["story/nodes/trial"])
    finish=json.loads(files["story/nodes/fortune"])
    if mod["version"]=="0.1.6":
        for index in (2,3,4,5):
            require(files[f"vfs/imagesets/portrait{index}0.png"].startswith(b"\x89PNG"),"missing portrait")
    else:
        require(not any(k.startswith("vfs/imagesets/") for k in files),"stock portrait collision")
        require(all(s["match"]=="unique" for s in (node["anchor"],node["resumeAt"],finish["anchor"])),
                "ordinal selector")
        require(not any(s.get("name") in ("giSetFullHP","giSetFullMP") for s in node["steps"]),"party healing")
        battle,=[s for s in node["steps"] if s["op"]=="battle"]
        require(battle["initialVitals"]=={"hp":"full","mp":"full"} and
                battle["settlement"]=={"ticket":"dream_guardian","experience":3600},"bad private battle policy")
        art=[s for s in node["steps"] if "portrait" in s]
        require(len(art)==27 and len({s["portrait"] for s in art})==4,"wrong portrait coverage")
        for s in art:
            require(files["vfs/portraits/"+s["portrait"]+".png"].startswith(b"\x89PNG") and s["left"] is True,
                    "missing portrait or changed side")
    content=json.loads(files["story/content/trial"])
    chamber=content["rooms"]["chamber"]
    boss=content["enemies"]["boss"]
    require(boss["id"]==2586 and boss["base"]==2585 and boss["fields"]["CA_MAX_HP"]==3600,"wrong boss")
    require(boss["fields"]["MA_MODEL"]=="DTG" and set(t["id"] for t in boss["skills"])=={5756,5856,7756,7856},
            "missing authored skills")
    require(finish["afterNode"]=="trial" and finish["steps"][0]["args"]==["M10","10","",True]
            and finish["when"]==[{"global":0,"cmp":"eq","value":61003}],"bad handover")
    require(not any(k.endswith(".csb") or k.endswith(".db") for k in files),"global replacement")
    require(len(files[f"vfs/story-scenes/{ID}/chamber.bsp"])>100000,"missing room")
    require("vfs/palmusic/dtr.mp3" in files,"missing score")
    actors={a["id"]:a for a in chamber["actors"]}
    require(len(actors)==len(chamber["actors"]),"duplicate actor")
    shots=files["vfs/q03/xn09/dtr.cam"]
    require(struct.unpack_from("<I",shots)==(20,),"incomplete camera table")
    voices=[]
    for s in node["steps"]:
        if s["op"]=="camera":
            require(s["shot"].encode()+b"\0" in shots,"missing shot")
        if s["op"]=="actor":
            a=actors[s["id"]]
            model=a["model"].lower()
            if model not in ("101","jqd"):
                require(f"vfs/{model}/{model}.dff" in files,"missing character")
                if "clip" in s:
                    require(s["clip"] in files[f"vfs/{model}/animations.lst"].decode().splitlines(),
                            f"unknown clip {model}")
        if s["op"]=="dialogue":
            voices.append(s["voice"])
            require(len(files["vfs/palsound/"+s["voice"]+".mp3"])>1024,"missing audio")
    for k,b in files.items():
        if k.endswith("/animations.lst"):
            for clip in b.decode().splitlines():
                require(k.rsplit("/",1)[0]+"/"+clip.lower()+".anm" in files,"missing animation")
    require(len(set(voices))==len(voices)==62,"voice mapping is not bijective")
    for path in ("z03","z07","x02","x03"):
        require(b"DTG\0" in files["vfs/dtg/"+path+".amf"],"missing DTG action messages")
    for count in (94,99):
        for result in ("win","loss","escape"):
            history=walk(node,count,result)
            stats=Counter(s["op"] for s in history)
            branch=[s["text"] for s in history if s["op"]=="dialogue"][3]
            require(("酒交齐了" if count==99 else "酒关算你们过了") in branch,"wrong branch")
            require(stats["battle"]==stats["room"]==stats["leave"]==1,"encounter leak")
            require(stats["dialogue"]==(61 if result=="win" else 58),"wrong line count")
            require((history[-1]["op"]=="resume")==(result=="win"),"loss cannot unlock fortune")
            if result=="win":
                require(stats["camera"]==46,"missing authored cut")
    print("PASS manifest, clips, portraits, cues, branches, solo encounter, handoff",
          hashlib.sha256(raw).hexdigest())
    if host:
        run([host,"inspect",package,folder/"trust.json"])
        plan=run([host,"plan",folder/"library",folder/"trust.json",folder/"profile.json"])
        if (folder/"profile.lock").exists():
            require(plan["lock"]==json.loads((folder/"profile.lock").read_bytes()),"lock changed")
        print("PASS signature/plan",plan["lockSha256"])


if __name__=="__main__":
    p=ArgumentParser(description=__doc__)
    p.add_argument("folder",type=Path)
    p.add_argument("--host",type=Path)
    args=p.parse_args()
    verify(args.folder,args.host)
