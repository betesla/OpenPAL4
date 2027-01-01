"""Re-import a progressed save, compare opaque layers and cold-start both profiles."""
import argparse
import json
from pathlib import Path
import re
import sys

from voyage import HERE, launch
from transfer import digest, transfer

sys.path.insert(0, str(HERE.parent/"world"))
from device import archive, sha


def check(condition, message):
    if not condition:
        raise ValueError(message)


def verify(args):
    args.output.mkdir(parents=True, exist_ok=False)
    original_hash = digest(args.original)
    first = archive(args.original.read_bytes())
    check(b"demo.trial" in first["layers"] and b"demo.wardrobe" in first["layers"], "wrong source slot")
    result = {"original":original_hash, "layers":sha(first["layers"]), "slots":[], "loads":[]}
    for path in args.stages:
        entry = archive(path.read_bytes())
        check(entry["lineage"] == first["lineage"] and entry["world"] == first["world"], f"wrong world: {path}")
        check(entry["layers"] == first["layers"], f"dormant layers changed: {path}")
        result["slots"].append(dict(path=str(path), hash=digest(path), base=sha(entry["base"])))
    source = args.stages[-1]
    check(entry["base"] != first["base"], "no base world progress")
    restored = transfer(args.launcher,source,args.output/"imported")
    for profile, label in (("mobile","without"), ("pc","with"), ("pc","again")):
        folder = args.output/label
        enabled = profile == "pc"
        same_chapter = args.story == 10600
        until = ("completed=1 replayed=0" if same_chapter else "reason=chapter") if enabled else "layer appearance="
        receipt = launch(args.exe,args.data,restored,args.packages/profile,folder,until,180,
                         route=["--test-seconds",180,"--audio-backend","null","--width",800,"--height",600])
        data = (folder/"logs/runtime.log").read_text("utf-8",errors="replace")
        base = re.search(r"layer base story=(\d+) money=(\d+) experience=(\d+)",data)
        check(base and int(base[1]) == args.story and int(base[3]) >= args.initial_xp, "lost base progress")
        check("layer appearance=" in data and "layer request=" not in data and "granted=" not in data,
              "wardrobe missing or old story replayed")
        gift = re.search(r"layer gift item=(\d+) base=(\d+) visible=(\d+)",data)
        check(bool(gift) == enabled and (not gift or int(gift[3]) == int(gift[2])+1),"gift projection")
        if enabled:
            check(("layer story completed=1 replayed=0" if same_chapter else
                   "SAVE_LAYER_SUSPENDED package=demo.trial reason=chapter") in data,"old scene still active")
            # A cold read of a wealthy but unarmed save must never buy the sword.
            blade = b"demo.blade" in first["layers"]
            balance = int(base[2])
            item = '"demo.blade/sword" attack=50' if blade else "null attack=0"
            check(f"layer shop base={balance} money={balance-(200 if blade else 0)} item={item}" in data,
                  "purchase receipt lost, replayed or invented on load")
        elif "layer shop " in data:
            raise ValueError("missing blade visible")
        result["loads"].append(dict(profile=profile, pid=receipt["pid"], display=receipt["display"],
                                    base=base.group(), gift=gift.group() if gift else None,
                                    observed=[s for s in data.splitlines() if s.startswith(("layer ","SAVE_LAYER_"))]))
    check(len({x["base"] for x in result["loads"]})==1,"different underlying base across launches")
    check(result["loads"][-1]["gift"] == result["loads"][-2]["gift"],"repeat grant")
    check(digest(args.original)==original_hash and digest(source)==digest(restored)==result["slots"][-1]["hash"],
          "player wrote into the original save")
    (args.output/"evidence.json").write_text(json.dumps(result,indent=2,ensure_ascii=False),encoding="utf-8")
    print(result["loads"][-1]["base"], result["loads"][-1]["gift"], result["layers"])


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("exe","data","packages","launcher","output","original"):
        p.add_argument("--"+name, type=Path, required=True)
    p.add_argument("--stages", type=Path, nargs="+", required=True)
    p.add_argument("--story", type=int, required=True)
    p.add_argument("--initial-xp",type=int,default=90)
    verify(p.parse_args())
