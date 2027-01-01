"""Assemble a *private* mobile trial from local, pinned assets. No game, downloads or source changes."""
import argparse
import hashlib
import io
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
import zipfile

from trial import ID, NAME, cast, enemy, program

HERE=Path(__file__).resolve().parent
TOOLS=HERE.parents[2]
REV="007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22"
BASE="pal4.base"


def dump(obj):
    return json.dumps(obj,ensure_ascii=False,separators=(",",":"),sort_keys=True).encode()


def run(args):
    p=subprocess.run(args,capture_output=True)
    if p.returncode:
        raise RuntimeError((p.stdout+p.stderr).decode("utf8","replace")[:1500])
    return json.loads(p.stdout)["data"]


def source(repo,dest):
    paths=["appearance","appearance.py","sleep_actor.py","deity_boss.py","bow_prop.py","dream_room.py",
           "camera","briefing.cs.inc","scene_entry.cs.inc","art-source/Night Question.mp3",
           "voice/audio","voice/lines.json","mod.json"]
    archive=subprocess.check_output(["git","-C",repo,"archive","--format=zip",REV+":source/content/"+ID,*paths])
    with zipfile.ZipFile(io.BytesIO(archive)) as src:
        src.extractall(dest)
    if json.loads((dest/"mod.json").read_bytes())["version"]!="0.1.6":
        raise ValueError("author version changed")


def materialize(refs,repo,project):
    resources={}
    def add(key,bytes_):
        key=key.lower()
        if key in resources or not bytes_:
            raise ValueError("duplicate or empty member "+key)
        name=f"content/m{len(resources):03d}.bin"
        (project/name).write_bytes(bytes_)
        resources[key]=name

    (project/"content").mkdir(parents=True,exist_ok=False)
    with tempfile.TemporaryDirectory(dir=project.parent) as work:
        src=Path(work)/"src"
        stage=Path(work)/"stage"
        source(repo,src)
        sys.path.insert(0,str(src))
        # Execute the pinned author's asset staging code only. Do not ship
        # its RW database, CS compiler, loader or game-wide replacement map.
        import appearance as art, deity_boss as deity, sleep_actor, dream_room, bow_prop
        sys.path.pop(0)
        voices={row["text"]:row["file"] for row in json.loads((src/"voice/lines.json").read_bytes())}
        node,finish=program(src,art.PORTRAIT_SLOTS,voices)
        from p8 import convert, CAPS
        content=dict(format=1,rooms=dict(chamber=dict(world="Q03",room="XN09",geometry="chamber",
                     spawn=[-18,1.1,-108],camera="DTR",actors=cast(bow_prop))),
                     enemies=dict(boss=enemy(deity)))
        convert(node,finish,content["enemies"]["boss"]["fields"]["CA_EXPERIENCE"])
        add("story/nodes/trial",dump(node))
        add("story/nodes/fortune",dump(finish))
        add("story/content/trial",dump(content))
        for name in sorted(voices.values()):
            if not re.fullmatch(r"dtrial_[a-z0-9_]+\.mp3",name):
                raise ValueError("invalid author clip")
            add("vfs/palsound/"+name,(src/"voice/audio"/name).read_bytes())
        add("vfs/palmusic/dtr.mp3",(src/"art-source/Night Question.mp3").read_bytes())
        add("vfs/q03/xn09/dtr.cam",(src/"camera/gamedata/editData/scene/Q03/XN09/DTR.cam").read_bytes())
        add(f"vfs/story-scenes/{ID}/chamber.bsp",
            dream_room.without_bed_table((refs/"world/XN09/XN09.bsp").read_bytes()))
        actors=refs/"PALActor"
        for model in art.MODEL_IDS:
            art.actor_overlay(actors/"106",src/"appearance",stage,model)
        sleep_actor.stage_sleep_actor(actors/"101",stage)
        deity.stage_deity(refs/"db/Pal4db.db",actors/"B08",stage)
        for alias in art.PORTRAIT_SLOTS:
            add("vfs/portraits/dream_trial_"+alias+".png",(src/"appearance"/(alias+".png")).read_bytes())
        clips={"DTC":["C11","C10"],"DTR":["C10"],"DTY":["C11"],"DTG":list(deity.ACTIONS)}
        for model,actions in clips.items():
            actor=stage/"gamedata/PALActor"/model
            def member(name):
                add(f"vfs/{model}/{name}",(actor/name).read_bytes())
            member(model+".dff")
            for file in sorted(actor.iterdir()):
                if re.fullmatch(model+r"_[1-5]\.(png|dds)",file.name) or file.name in {"DTC_ys.png","DTY_by.png","DTR_yy.png"}:
                    member(file.name)
            add(f"vfs/{model}/animations.lst",("\n".join(actions)+"\n").encode())
            for action in actions:
                member(action+".anm")
                if model=="DTG" and (actor/(action+".amf")).exists():
                    member(action+".amf")
            if model=="DTG":
                member("DTG.tab")
        if len([k for k in resources if k.startswith("vfs/portraits/")])!=4:
            raise ValueError("portrait staging failed")
        print("source",REV,"voices",len(voices),"steps",len(node["steps"]),"assets",len(resources),flush=True)
    metadata=dict(format=1,id=ID,role="extension",version="0.2.0",hostApi="^1.0.0",
                  work=dict(id=ID,name=NAME,members=[ID],families=[f"vfs/{k.lower()}/" for k in clips]),
                  requires={"packages":{BASE:"^1.0.0"},"capabilities":CAPS},resources=resources)
    (project/"mod.json").write_bytes(dump(metadata))


def main(a):
    root=a.output.resolve()
    if root.is_relative_to(TOOLS.parents[1]):
        raise ValueError("Private output must be outside the worktree")
    project=root/"project"
    if not a.prepared:
        root.mkdir(parents=True,exist_ok=False)
        materialize(a.refs,a.repo,project)
    lib=root/"library"
    lib.mkdir(exist_ok=True)
    package=lib/(ID+".p4mod")
    result=run([sys.executable,"-B",TOOLS/"build.py",project,package,"--host",a.host,"--key",a.key])
    shutil.copyfile(a.base/"library"/(BASE+".p4mod"),lib/(BASE+".p4mod"))
    trust={ID:result["publicKey"],BASE:json.loads((a.base/"trust.json").read_bytes())[BASE]}
    (root/"trust.json").write_bytes(dump(trust))
    (root/"profile.json").write_bytes(dump(dict(base=BASE,enabled=[ID])))
    print(package,package.stat().st_size,"SHA256",hashlib.sha256(package.read_bytes()).hexdigest(),flush=True)
    plan=run([a.host,"plan",lib,root/"trust.json",root/"profile.json"])
    (root/"profile.lock").write_bytes(dump(plan["lock"]))
    print("PLAN",plan["lockSha256"])


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("repo","refs","host","base","key","output"):
        p.add_argument("--"+name,required=True,type=Path)
    p.add_argument("--prepared",action="store_true",help="Re-sign the already staged private project")
    main(p.parse_args())
