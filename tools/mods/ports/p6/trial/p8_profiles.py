"""Build isolated signed P8 collision, migration, await and combat fixtures. No player."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

from package import BASE, ID, TOOLS, dump, run
from check import verify, require

sys.path.insert(0,str(TOOLS/"ports/p7"))
from stage import members,archive,sign

PRE="demo.prologue"
POST="demo.epilogue"
ANCHOR=dict(op="giCameraRunSingle",match="unique",expected=["007",True])
NODE="story/nodes/"


def node(phase,steps,anchor=ANCHOR):
    return dict(format=1,module="M10",entry="shiyi001",mode=phase,anchor=anchor,steps=steps)


def wait(source,target=None):
    test=dict(op="await",name="ready",source=source,limit=90,yes="ready",no="unavailable")
    if target:test["target"]=target
    return [test,dict(op="label",name="unavailable"),dict(op="original"),dict(op="label",name="ready")]


def build(a):
    require(not a.out.exists() and not a.out.is_relative_to(TOOLS.parents[1]),"choose a fresh private output")
    verify(a.source,a.host)
    trust=json.loads((a.source/"trust.json").read_bytes())
    key=sign("public",a.key).decode().strip()
    require(trust[ID]==key,"need the supplied work's signing identity")
    lib=a.source/"library"
    trial=(lib/(ID+".p4mod")).read_bytes()
    require(hashlib.sha256(trial).hexdigest()==json.loads((a.source/"profile.lock").read_bytes())["packages"][ID]["digest"],
            "source lock mismatch")
    files=members(trial)
    manifest=json.loads(files["mod.json"])
    require(manifest["version"]=="0.2.0","upgrade the trial first")
    cache=a.out/"authors"
    cache.mkdir(parents=True)

    def fixture(owner,docs,script=None):
        project=cache/owner
        (project/"content").mkdir(parents=True)
        resources={}
        for name,doc in docs.items():
            p="content/"+name+".json"
            (project/p).write_bytes(dump(doc))
            resources[NODE+name]=p
        meta=dict(format=1,id=owner,version="1.0.0",hostApi="^1.0.0",role="extension",resources=resources,
                  requires=dict(capabilities=["vk.story.compose@1","vk.story.wait@1"]))
        if script:
            (project/"src").mkdir()
            (project/"src/main.ts").write_text(script,encoding="utf8")
            meta.update(entry="src/main.ts",events={"story.await":"decide"})
            meta["requires"]["capabilities"]+=["vk.scope@1","vk.story.await@1","vk.checkpoint.publish@1"]
        (project/"mod.json").write_bytes(dump(meta))
        path=cache/(owner+".p4mod")
        result=run([sys.executable,"-B",TOOLS/"build.py",project,path,"--host",a.host,"--key",a.key])
        require(result["publicKey"]==key,"wrong fixture author")
        return path.read_bytes()

    def plan(name,packages,error=None,selection=None):
        root=a.out/name
        dest=root/"library"
        dest.mkdir(parents=True)
        shutil.copyfile(lib/(BASE+".p4mod"),dest/(BASE+".p4mod"))
        for owner,data in packages.items():
            (dest/(owner+".p4mod")).write_bytes(data)
        prof=dict(base=BASE,enabled=list(packages))
        if selection:prof.update(resources=selection)
        (root/"profile.json").write_bytes(dump(prof))
        (root/"trust.json").write_bytes(dump({BASE:trust[BASE],**{owner:key for owner in packages}}))
        args=[dest,root/"trust.json",root/"profile.json",root/"profile.lock"]
        if error:
            proc=subprocess.run([a.host,"apply",*args],capture_output=True)
            failure=(proc.stdout+proc.stderr).decode("utf8","replace")
            require(proc.returncode and error in failure and not args[-1].exists(),name+": "+failure[:420])
            (root/"rejected.txt").write_text(failure,encoding="utf8")
            print("Rejected",name,error)
        else:
            live=run([a.host,"apply",*args])
            require(live["lockSha256"]==run([a.host,"replay",*args])["lockSha256"],"replay mismatch")
            print("Profile",name,live["lockSha256"])
            return json.loads(args[-1].read_bytes())

    resume=[dict(op="resume")]
    pre=fixture(PRE,dict(prelude=node("before",wait("resource","story/rules")+resume)))
    post=fixture(POST,dict(
        afterglow=node("after",wait("dialogue")+resume),
        interlude=node("before",[dict(op="dialogue",text="酒意散尽，前路又是一番光景。"),*resume],
                       dict(op="giScriptMusicStop",match="unique",expected=[1,2.5]))))
    trio={PRE:pre,ID:trial,POST:post}
    a1=plan("trio",trio)
    a2=plan("reverse",dict(reversed(list(trio.items()))))
    require(a1==a2,"package insertion order changed resolved plan")
    plan("disabled",{})
    rival=fixture("demo.rival",dict(rival=node("around",resume)))
    plan("ambiguous",{ID:trial,"demo.rival":rival},"exclusive story trigger")
    selected=fixture("demo.selection",dict(trial=node("around",resume)))
    plan("selected",{ID:trial,"demo.selection":selected},selection={NODE+"trial":ID})
    for kind in ("changed","suspended","error","loss","escape","badmigration","duplicate"):
        data=files.copy()
        p=manifest["resources"][NODE+"trial"]
        doc=json.loads(data[p])
        battle=next(s for s in doc["steps"] if s["op"]=="battle")
        failure=None
        if kind=="changed":
            line=next(s for s in doc["steps"] if s["op"]=="dialogue")
            line["text"]+="……"
        if kind=="suspended":doc["checkpointSchema"]+=1
        if kind=="error":battle["settlement"]["items"]={"999999999":1}
        if kind in ("loss","escape"):
            # Allow control to return to the caller. The unmodified work's
            # gameOver=true is deliberately unsuitable for this assertion.
            battle["gameOver"]=False
            path=manifest["resources"]["story/content/trial"]
            catalog=json.loads(data[path])
            fields=catalog["enemies"]["boss"]["fields"]
            if kind=="loss":fields.update(CA_PHYSICAL=5000,CA_SPEED=500,CA_MAX_HP=24000)
            else:fields.update(IS_BOSS=0,CA_SPEED=1,CA_LUCKY=1)
            data[path]=dump(catalog)
        if a.short_failures and kind in ("error","loss","escape"):
            # Negative fixtures still enter the real room, keep the original
            # encounter and outcome targets and drive combat via game inputs.
            # Avoid replaying all cinematics while iterating on a failure.
            steps=doc["steps"]
            entry=next(i for i,s in enumerate(steps) if s["op"]=="checkpoint")
            room=next(i for i,s in enumerate(steps) if s["op"]=="room")
            doc["steps"]=steps[entry:room+1]+steps[steps.index(battle):]
        if kind=="badmigration":
            doc["migrations"][0]["labels"]["threshold"]="won"
            failure="safe checkpoint"
        if kind=="duplicate":
            # Second declaration is never reached, but still competes for the same grant.
            i=doc["steps"].index(battle)
            doc["steps"].insert(i,battle)
            failure="duplicate settlement ticket"
        data[p]=dump(doc)
        plan(kind,{ID:archive(data,a.key)},failure)
    delay=[dict(op="checkpoint",name="lobby"),
           dict(op="await",source="event",name="ready",limit=3600,yes="ok",no="timeout",cancel="closed"),
           dict(op="label",name="ok"),dict(op="original"),
           dict(op="label",name="timeout"),dict(op="original"),
           dict(op="label",name="closed"),dict(op="resume")]
    script="""function init():number{return 0;}
function decide(x:any):any{
  if(x.snapshot.poll===150)return {commands:[{op:"story.cancel"}]};
  return {};
}
"""
    lobby=fixture("demo.lobby",dict(lobby=node("before",delay)),script)
    plan("await",{"demo.lobby":lobby,ID:trial})
    print("PASS signed P8 profiles and rejection cases")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("source","key","host","out"):
        parser.add_argument("--"+name,type=lambda x:Path(x).resolve(),required=True)
    parser.add_argument("--short-failures",action="store_true",help="Skip pre-battle cutscenes only for the three failure fixtures")
    build(parser.parse_args())
