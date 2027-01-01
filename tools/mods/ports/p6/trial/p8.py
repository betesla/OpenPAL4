"""Upgrade only the pinned 0.1.6 work, retaining signed owner and optional trial seeds."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

from package import BASE, ID, REV, TOOLS, dump, run
from check import verify

# The two audited legacy packages predate node/flow identities. Do not
# implicitly accept a new binary just because its version string agrees.
LEGACY=("387c60c16438638e748c5ded127da19771014c1d7a7fe88ce701c7123c39fa1f",
        "e5a3cfebef94ee9de6a45f16f85e1ff868e62fe3703ac93fa3d1a73be16fcd43")
CAPS=["vk.encounter.begin@1","vk.encounter.settle@1","vk.checkpoint.publish@1",
      "vk.checkpoint.migrate@1","vk.story.compose@1"]
PORTRAITS={"104G":("dtra",2),"107H":("dtrb",3),"216B":("dtrc",5),"206B":("dtrd",4)}


def convert(node,finish,experience):
    if node["anchor"]["expected"]!=["007",True] or node["entry"]!="shiyi001":
        raise ValueError("unexpected trial anchor")
    for desc in (node,finish):
        desc["mode"]="around"
        for name in ("anchor","resumeAt"):
            if name in desc:
                sel=desc[name]
                sel.pop("occurrence")
                sel.pop("count")
                sel["match"]="unique"
    node["checkpointSchema"]=2
    node["migrations"]=[dict(labels=dict(threshold="threshold"),**{"from":old}) for old in LEGACY]
    out=[]
    pending={}
    staged=[]
    used=Counter()
    for step in node["steps"]:
        if pending and step["op"]!="dialogue":
            raise ValueError("custom portrait not followed by a line")
        if step["op"]=="dialogue" and pending:
            step.update(pending)
            used[step["portrait"]]+=1
            pending={}
        if step["op"]=="call":
            if step["name"]=="giSetPortrait" and step["args"][0] in PORTRAITS:
                key,left=step["args"]
                pending=dict(portrait="dream_trial_"+PORTRAITS[key][0],left=left)
                continue
            if step["name"] in ("giSetFullHP","giSetFullMP"):
                staged.append(step["name"])
                continue
        if step["op"]=="battle":
            if sorted(staged)!=["giSetFullHP","giSetFullMP"] or step.pop("party")!=[1001] or experience!=3600:
                raise ValueError("unrecognized source encounter")
            staged=[]
            step.update(participants=[1001],initialVitals=dict(hp="full",mp="full"),
                        settlement=dict(ticket="dream_guardian",experience=experience))
        out.append(step)
    if staged or pending or sum(used.values())!=27 or len(used)!=4:
        raise ValueError("untranslated hero or portrait")
    node["steps"]=out


def upgrade(a):
    sys.path.insert(0,str(TOOLS/"ports/p7"))
    from stage import members,archive,sign
    if a.out.is_relative_to(TOOLS.parents[1]) or a.out.exists():
        raise ValueError("use a fresh private folder outside checkout")
    src=a.source/"library"/(ID+".p4mod")
    trust=json.loads((a.source/"trust.json").read_bytes())
    if trust[ID]!=sign("public",a.key).decode().strip():
        raise ValueError("not the original signing identity")
    verified=run([a.host,"inspect",src,a.source/"trust.json"])
    raw=src.read_bytes()
    if verified["digest"] not in LEGACY or hashlib.sha256(raw).hexdigest()!=verified["digest"]:
        raise ValueError("requires the verified P6 or P7 input")
    files=members(raw)
    manifest=json.loads(files["mod.json"])
    keys=manifest["resources"]
    trial=keys["story/nodes/trial"]
    fortune=keys["story/nodes/fortune"]
    node,finish=json.loads(files[trial]),json.loads(files[fortune])
    config=json.loads(files[keys["story/content/trial"]])
    convert(node,finish,config["enemies"]["boss"]["fields"]["CA_EXPERIENCE"])
    files[trial]=dump(node)
    files[fortune]=dump(finish)
    for alias,index in PORTRAITS.values():
        image=keys.pop(f"vfs/imagesets/portrait{index}0.png")
        data=subprocess.check_output(["git","-C",a.repo,"show",
            REV+f":source/content/{ID}/appearance/{alias.upper()}.png"])
        files[image]=data
        keys["vfs/portraits/dream_trial_"+alias+".png"]=image
    manifest["version"]="0.2.0"
    manifest.setdefault("requires",{})["capabilities"]=CAPS
    files["mod.json"]=dump(manifest)
    lib=a.out/"library"
    lib.mkdir(parents=True)
    (lib/src.name).write_bytes(archive(files,a.key))
    shutil.copyfile(a.source/"library/pal4.base.p4mod",lib/"pal4.base.p4mod")
    (a.out/"trust.json").write_bytes(dump({key:trust[key] for key in (BASE,ID)}))
    (a.out/"profile.json").write_bytes(dump(dict(base=BASE,enabled=[ID])))
    run([a.host,"apply",lib,a.out/"trust.json",a.out/"profile.json",a.out/"profile.lock"])
    verify(a.out,a.host)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for opt in ("source","repo","key","host","out"):
        p.add_argument("--"+opt,type=lambda x:Path(x).resolve(),required=True)
    upgrade(p.parse_args())
