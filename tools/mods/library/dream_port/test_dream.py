"""Read only manifest and three story JSON members of a previous local export."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import sys

import dream
from prepare import IDS,transform_trial


def main(a):
    sys.path.insert(0,str(a.p8_tools))
    from check import walk
    manifest=json.loads((a.previous_project/"mod.json").read_bytes())
    dream.need(manifest["id"]==IDS[0] and manifest["version"]=="0.2.1","expected prior story export")
    files={}
    for key in dream.PIN:
        name=manifest["resources"][key]
        path=(a.previous_project/name).resolve(strict=True)
        dream.need(path.is_relative_to(a.previous_project.resolve()) and path.stat().st_size<512*1024,"invalid JSON asset")
        files[name]=path.read_bytes()
    old=deepcopy(manifest)
    new=transform_trial(manifest,files,a.repo,a.revision)
    node_path=manifest["resources"][dream.TRIAL]
    dream.need(list(new)==[node_path] and manifest["trials"][0]["instructions"]==dream.ENTRY_TEXT, "wrong export")
    old["trials"]=manifest["trials"]
    dream.need(old==manifest and dream.upgrade(deepcopy(old),files)==new,"unrelated edit or nondeterminism")
    node=json.loads(new[node_path])
    paths=dream.check_paths(node,walk)
    def rejected(operation):
        try:
            operation()
        except ValueError:
            return
        raise ValueError("negative control passed")
    for path in files:
        broken=files.copy()
        broken[path]+=b" "
        rejected(lambda:dream.upgrade(deepcopy(manifest),broken))
    broken=deepcopy(node)
    steps=broken["steps"]
    i=steps.index(dict(op="label",name="drank"))
    steps.insert(i+2,steps.pop(i))
    rejected(lambda:dream.check_paths(broken,walk))
    wrong=deepcopy(node)
    next(s for s in wrong["steps"] if s["op"]=="battle")["win"]="farewell"
    rejected(lambda:dream.check_paths(wrong,walk))
    bad=deepcopy(node)
    bad["migrations"].pop()
    rejected(lambda:dream.check_paths(bad,walk))
    print(json.dumps(dict(offline=True,paths=len(paths),cold=["threshold","farewell"],negatives=6,
                          node=dream.sha(new[node_path]),
                          flow=dream.flow(node,json.loads(files[manifest["resources"][dream.CONTENT]])))))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("previous-project","p8-tools","repo"):
        p.add_argument("--"+key,type=Path,required=True)
    p.add_argument("--revision",required=True)
    main(p.parse_args())
