"""Generate independent, checkpoint-guarded NPC dialogue cases for one Q03 scene."""

import argparse
import json
import math
from pathlib import Path
import re
import struct

from maze_floor_route import load_floor, locate


INVENTORY = Path(__file__).parent / "vk_story_fixtures/shouyang_inventory.json"
SOUND_ONLY = {"func4058", "func4159"}
NEAR_OFFSETS = ((14, 0), (-14, 0), (0, 14), (0, -14), (10, 10), (-10, -10), (0, 0))
FALLBACK_OFFSETS = ((24, 0), (-24, 0), (0, 24), (0, -24), (20, 16), (-20, 16), (20, -16), (-20, -16))


def radius(record):
    return struct.unpack("<f", struct.pack("<I", record["flags"][2]))[0]


def standing_position(record, residents, floor):
    x, y, z = record["position"]
    candidates = []
    for dx, dz in (*NEAR_OFFSETS, *FALLBACK_OFFSETS):
        point = (x + dx, y, z + dz)
        try:
            _, ground = locate(floor, point)
        except ValueError:
            continue
        if abs(y - ground) > 24 or math.dist((x, y, z), (point[0], ground, point[2])) >= radius(record):
            continue
        candidate = (point[0], ground, point[2])
        clearance = min((math.dist(candidate, other["position"]) for other in residents if other is not record),
                        default=100.0)
        candidates.append(((dx, dz) in NEAR_OFFSETS, clearance, candidate))
    if not candidates:
        raise ValueError(f"no grounded standing position near {record['id']}")
    _, _, (px, py, pz) = max(candidates)
    return [f"{value:.4f}" for value in (px, py + 1, pz)]


def make_plan(scene, story, floor, records, runtime_scene=None):
    residents = [record for record in records if record["flags"][1] and record["script"]]
    coverage = {}
    steps = []
    skipped = []
    for record in residents:
        script = record["script"]
        if script.startswith("func500"):
            continue
        try:
            position = standing_position(record, residents, floor)
        except ValueError:
            skipped.append(record["id"])
            continue
        npc = record["id"]
        name = f"q03-{scene.lower()}-npc-{npc.lower()}"
        coverage[name] = "interaction"
        mode = "--test-npc-dialogue"
        result = "dialog completed[\\s\\S]*test scene interaction sent=1 dialogue=1 restored=1"
        if script in SOUND_ONLY:
            mode = "--test-npc-action"
            result = (r"game call 133 story \d+ s:5742303230 i:1[\s\S]*"
                      "test scene interaction sent=1 dialogue=0 restored=1")
        regex = (f"test scene interaction SDL Space target={re.escape(npc)}[\\s\\S]*"
                 f"EVF push world=Q03 entry=void {re.escape(script)}\\(\\)[\\s\\S]*{result}")
        steps.append({"id": name, "args": ["--test-loaded-story", str(story), mode, npc,
                                           "--test-position", *position, "--test-position-scene", f"Q03/{runtime_scene or scene}",
                                           "--test-story-speed-10x", "--no-shadows", "--test-seconds", "16"],
                      "timeout_seconds": 28,
                      "expect": [{"file": "logs/runtime.log", "regex": regex, "covers": name}]})
    return {"checkpoint_only": True, "seed": 362668717, "coverage": coverage, "steps": steps}, skipped


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scene")
    parser.add_argument("story", type=int)
    parser.add_argument("geometry", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--runtime-scene", help="shared geometry scene name for a logical variant")
    options = parser.parse_args()
    records = json.loads(INVENTORY.read_text(encoding="utf-8"))["scenes"][options.scene]["npcs"]
    plan, skipped = make_plan(options.scene, options.story, load_floor(options.geometry), records, options.runtime_scene)
    options.output.write_text(json.dumps(plan, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Generated {len(plan['steps'])} NPC cases. Without nearby ground: {', '.join(skipped) or 'none'}")


if __name__ == "__main__":
    main()
