"""Verify a single VK field encounter: prompt -> automatic victory -> despawn."""

import argparse
import json
from pathlib import Path


def check(logs: Path, monster: str):
    def read(name):
        return json.loads((logs / name).read_bytes())

    rows = [json.loads(line) for line in (logs / "combat-inputs.jsonl").read_bytes().splitlines()]
    observations = [r for r in rows if r.get("observation")]
    if not any(r["observation"] == "choice" and r.get("injected") for r in observations):
        raise ValueError("missing field prompt confirmation")
    turns = [r for r in observations if r["system_phase"] in (2, 3, 4, 5) and r["actors"]]
    if not turns or any(r["control_started"] or r["injected"] for r in turns):
        raise ValueError("expected automatic turns without player commands")
    last = observations[-1]
    result = last["observation"], last["application_state_id"], last["system_result"]
    if result != ("scene_return", 1, 1):
        raise ValueError(f"not a field victory: {result}")

    def party(event):
        (players,) = [r["players"] for r in rows if r.get("event") == event]
        return {p["role"]: (p["hp"], p["mp"], p["rage"]) for p in players}

    final = party("battle_final_players")
    if not final or final != party("scene_after_combat"):
        raise ValueError("party writeback mismatch")

    monsters = read("route-monsters-final.json")["monsters"]
    (index,) = [i for i, m in enumerate(monsters) if m["name"] == monster]
    for name, expected in (("route-final", True), ("after-combat", False)):
        actors = read(f"monster-scene-{name}.json")["actors"]
        (actor,) = [a for a in actors if a["index"] == index]
        if actor["active"] != expected or actor["registered"] != expected:
            raise ValueError(f"{monster}: unexpected {name} state {actor}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", type=Path)
    parser.add_argument("monster", help="scene instance name, e.g. m01-03-03")
    args = parser.parse_args()
    check(args.logs, args.monster)
