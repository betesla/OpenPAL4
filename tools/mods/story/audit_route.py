"""Replay the repository's actual route assertions against an isolated transfer chain."""
import argparse
import json
from pathlib import Path
import re
import sys

from voyage import HERE
from transfer import digest, ROUTES
sys.path.insert(0,str(HERE.parent/"world"))
from device import archive, sha


def audit(first, folders):
    plan = json.loads((ROUTES/"vk_story_qingluan_taiping.json").read_bytes())
    original = archive(first.read_bytes())
    parent = first
    stages = []
    for folder in folders:
        step = next(s for s in plan["steps"] if s["id"] == folder.name)
        receipt = json.loads((folder/"receipt.json").read_bytes())
        if receipt.get("processExit") != 0 or receipt.get("status")!="observed":
            raise ValueError(f"{folder.name}: not a clean completed process")
        loaded = folder/"private/save/0.dat"
        saved = folder/"private/save/99.dat"
        if digest(parent) != digest(loaded):
            raise ValueError(f"{folder.name}: input discontinuity")
        current = archive(saved.read_bytes())
        if any(original[k] != current[k] for k in ("world","lineage","layers")):
            raise ValueError(f"{folder.name}: world/lineage/layers changed")
        if archive(loaded.read_bytes())["base"] == current["base"]:
            raise ValueError(f"{folder.name}: no base progress")
        tests = []
        logs = {}
        for item in step["expect"]:
            location = item["file"]
            if location not in logs:
                logs[location] = (folder/location).read_text(encoding="utf-8",errors="replace")
            if not re.search(item["regex"],logs[location]):
                raise ValueError(f"{folder.name}: no evidence for {item['covers']}: {item['regex']}")
            tests.append(item["covers"])
        command = receipt["command"]
        stages.append({"stage":folder.name, "assertions":tests, "input":digest(loaded), "output":digest(saved),
                       "layers":sha(current["layers"]), "pid":receipt["pid"],"seconds":receipt["elapsed"],
                       "hpLock":"--test-combat-party-hp100" in command,
                       "stagedPosition":"--test-stage-position" in command or "--test-position" in command,
                       "story":int(command[command.index("--test-stop-story")+1])})
        parent = saved
    return stages


if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--first",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("folders",nargs="+",type=Path)
    a=p.parse_args()
    rows=audit(a.first,a.folders)
    a.output.write_text(json.dumps(rows, indent=2),encoding="utf-8")
    for row in rows:
        print(row["stage"],len(row["assertions"]),row["story"],"hpLock",row["hpLock"])
