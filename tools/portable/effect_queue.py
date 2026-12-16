"""Plan private original / VK recaptures, without launching or modifying the game."""

import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path


def plan(inventory, progress, capture, size=16):
    """Keep wins, real failures, missing assets and weapon attachments out of relaunches."""
    if not 1 <= size <= 32:
        raise ValueError("expected 1 to 32 cues per row")
    with progress.open(encoding="utf-8-sig", newline="") as source:
        rows = {r["特效文件"].casefold(): r for r in csv.DictReader(source)}
    with capture.open(encoding="utf-8-sig", newline="") as source:
        short = {r["stem"] for r in csv.DictReader(source, delimiter="\t")
                 if r["status"] == "ended" and int(r["ms"]) <= 4000}
    groups = defaultdict(list)
    effects = json.loads(inventory.read_text(encoding="utf-8-sig"))["effects"]
    for e in effects:
        if e["type"] != "eft":
            continue
        key, name = e["file"].casefold(), e["id"]
        row = rows[key]
        if row["RGB验收"] in ("达标", "未达标") or row["处理状态"] == "缺资源":
            continue
        # Never put a persistent emitter in front of short cues. Spatial
        # separation prevents overlap, not consumption of the shared RNG.
        parts = e.get("element_counts", {})
        if name.upper().startswith("CA") or row["处理状态"] == "仅镜头":
            family = "camera"
        elif name in short:
            family = "short"
        elif "CameraObject" in parts:
            family = "motion"
        elif "RtkPrtStdAtomicObject" in parts or "EffectObject" in parts:
            family = "emitter"
        else:
            family = "geometry"
        repeat = row["RGB验收"] != "未同步"
        groups[repeat, family].append(name)
    result = []
    for repeat in (False, True):
        for family in ("short", "geometry", "motion", "emitter", "camera"):
            names = sorted(groups[repeat, family], key=str.casefold)
            for first in range(0, len(names), size):
                result.append({"family": family, "retry": repeat,
                               "names": names[first:first + size]})
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ("inventory", "progress", "capture", "output"):
        parser.add_argument("--" + field, type=Path, required=True)
    parser.add_argument("--size", type=int, default=16)
    args = parser.parse_args()
    tasks = plan(args.inventory, args.progress, args.capture, args.size)
    args.output.write_text(json.dumps(tasks, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(len(tasks), "batches;", sum(len(t["names"]) for t in tasks), "effects")
