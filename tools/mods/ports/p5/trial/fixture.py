"""Generate private signed P5 trials from the pinned author's original dialogue and voices."""
import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE=Path(__file__).resolve().parent
TOOLS=HERE.parents[2]
REV="007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22"
ID="local.dream.node"
BASE="pal4.base"


def save(path,value):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(json.dumps(value,sort_keys=True,separators=(",",":"),ensure_ascii=False),encoding="utf8")


def request(command):
    reply=subprocess.run(command,capture_output=True)
    if reply.returncode:
        raise RuntimeError((reply.stdout+reply.stderr).decode("utf8","replace")[:1600])
    return json.loads(reply.stdout)["data"]


def lines(repo):
    def read(key):
        return subprocess.check_output(["git","-C",repo,"show",
            REV+":source/content/beifeng7p.dream_trial/"+key])
    audio={item["text"]:item["file"] for item in json.loads(read("voice/lines.json"))}
    entries=[]
    clips={}
    for part in ("briefing","scene_entry"):
        source=read(part+".cs.inc").decode()
        if part=="briefing":
            assert "maze_var2 >= 99" in source
        else:
            room=len(entries)
            fight=room+source.split('giStartCombat("M04");')[0].count('giTalk(')
        for line in re.findall(r'giTalk\("([^"]+)"',source):
            name=audio[line]
            if not re.fullmatch(r"dtrial_[a-z0-9_]+\.mp3",name) or name in clips:
                raise ValueError("Unexpected voice mapping")
            clips[name]=read("voice/audio/"+name)
            entries.append(dict(op="dialogue",voice=name[:-4],text=line))
    if (len(entries),room,fight,len(clips))!=(62,9,59,62):
        raise ValueError("Unexpected trial layout")
    return entries,clips,room,fight


def documents(mode,entries,room,fight):
    m10=mode=="wine"
    full=mode in ("wine","full")
    # M01 starts before the blackout, not during it. Both test routes are
    # distinct from the production M10 entry and never modify the original CSB.
    if m10:
        doc=dict(format=1,module="M10",entry="shiyi001",
                 anchor=dict(op="giCameraRunSingle",occurrence=1,count=7,expected=["007",True]),
                 resumeAt=dict(op="giFlashOutBlack",occurrence=0,count=1,expected=[1.5,True,True]))
    else:
        doc=dict(format=1,module="M01",entry="func2003",
                 when=[{"global":0,"cmp":"eq","value":10600}],
                 anchor=dict(op="giFlashOutBlack",occurrence=0,count=1,expected=[1.5,True,True]))
    if mode=="chain":
        doc["mode"]="chain"
    steps=[dict(op="wait",seconds=0.15)]
    if full:
        steps.extend(entries[:3])
        steps.extend([{"op":"branch","if":{"global":2,"cmp":"ge","value":99},"yes":"full","no":"timeout"},
                      dict(op="label",name="full"), entries[3],
                      dict(op="jump",to="common"),
                      dict(op="label",name="timeout"), entries[4],dict(op="label",name="common")])
        steps.extend(entries[5:room])
    else:
        steps.append(entries[0])
    steps.extend([dict(op="checkpoint",name="threshold"),dict(op="room",key="chamber")])
    steps.extend(entries[room:fight] if full else [entries[fight-1]])
    steps.extend([dict(op="battle",key="boss",world="M04" if m10 else "M01",
                       party=[1001],win="victory",loss="failed",escape="failed"),
                  dict(op="label",name="failed"),dict(op="leave"),dict(op="original"),
                  dict(op="label",name="victory")])
    steps.extend(entries[fight:] if full else [entries[-1]])
    steps.extend([dict(op="leave"),dict(op="resume")])
    if mode=="post":
        # Only declare a checkpoint once the encounter and all room handles are gone.
        steps.remove(dict(op="checkpoint",name="threshold"))
        steps.insert(-1,dict(op="checkpoint",name="cleared"))
    if mode=="repeat":
        # The application outlives both encounters. Reusing the same row ID
        # proves the previous overlay was actually removed, not just hidden.
        at=next(i for i,s in enumerate(steps) if s["op"]=="battle")
        steps[at:at]=[dict(steps[at],win="again"),dict(op="label",name="again")]
    doc["steps"]=steps
    room_ref={"world":"Q03","room":"XN09","spawn":[-18,1.1,-108],
              "actors":[{"model":"101","position":[-18,1.1,-108],"yaw":18.0},
                        {"model":"106","position":[-23,19.9,-184],"yaw":347.0}]} if m10 else {"world":"M01","room":"1"}
    content=dict(format=1,rooms=dict(chamber=room_ref),
                 enemies=dict(boss=dict(id=2586,base=2501,fields={"CA_MAX_HP":10})))
    if mode=="missing":
        # Known-good private room; only the runtime template resolution fails.
        content["enemies"]["boss"]["base"]=999999
    if mode=="loss":
        content["enemies"]["boss"]["fields"]={"CA_MAX_HP":50000,"CA_PHYSICAL":9000,"CA_SPEED":700}
    return doc,content


def prepare(a):
    root=a.output.resolve()
    if root.is_relative_to(TOOLS.parents[1]):
        raise ValueError("private output must be outside the repository")
    root.mkdir(parents=True,exist_ok=False)
    entries,clips,room,fight=lines(a.repo)
    for mode in a.modes:
        folder=root/mode
        project=folder/"project"
        lib=folder/"library"
        lib.mkdir(parents=True)
        doc,content=documents(mode,entries,room,fight)
        save(project/"content/node.json",doc)
        save(project/"content/content.json",content)
        resources={"story/nodes/trial":"content/node.json","story/content/trial":"content/content.json"}
        for step in doc["steps"]:
            if step["op"]!="dialogue":
                continue
            name=step["voice"]+".mp3"
            member="content/"+name
            (project/member).write_bytes(clips[name])
            resources["vfs/palsound/"+name]=member
        save(project/"mod.json",dict(format=1,id=ID,role="extension",version="0.5.0",hostApi="^1.0.0",
                                     requires={"packages":{BASE:"^1.0.0"}},resources=resources))
        package=lib/(ID+".p4mod")
        report=request([sys.executable,"-B",TOOLS/"build.py",project,package,
                        "--host",a.host,"--key",a.key])
        shutil.copyfile(a.base/"library"/(BASE+".p4mod"),lib/(BASE+".p4mod"))
        trust={BASE:json.loads((a.base/"trust.json").read_bytes())[BASE],ID:report["publicKey"]}
        enabled=[ID]
        if mode in ("chain","conflict"):
            # The dependent sorts lexically first. Its actual dispatch must be second.
            tail="local.after.node"
            extra=folder/"tail"
            action=dict(doc,steps=[dict(op="wait",seconds=0.25),dict(op="resume")])
            save(extra/"content/node.json",action)
            save(extra/"mod.json",dict(format=1,id=tail,version="1.0.0",role="extension",hostApi="^1.0.0",
                                       requires={"packages":{BASE:"^1.0.0",ID:"0.5.0"}},
                                       resources={"story/nodes/after":"content/node.json"}))
            result=request([sys.executable,"-B",TOOLS/"build.py",extra,lib/(tail+".p4mod"),
                            "--host",a.host,"--key",a.key])
            enabled.insert(0,tail)
            trust[tail]=result["publicKey"]
        save(folder/"trust.json",trust)
        save(folder/"profile.json",{"base":BASE,"enabled":enabled})
        if mode=="conflict":
            print(mode,"two exclusive owners; must fail planning",flush=True)
            continue
        plan=request([a.host,"plan",lib,folder/"trust.json",folder/"profile.json"])
        save(folder/"profile.lock",plan["lock"])
        print(mode,plan["lockSha256"],"steps",len(doc["steps"]),"voices",len(resources)-2,flush=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for opt in ("repo","host","base","key","output"):
        p.add_argument("--"+opt,required=True,type=Path)
    modes=("short","full","wine","chain","missing","conflict","post","loss","repeat")
    p.add_argument("--modes",nargs="+",choices=modes,default=modes)
    prepare(p.parse_args())
