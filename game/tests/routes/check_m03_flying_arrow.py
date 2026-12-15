"""Check a VK M03B 5501 replay without mistaking the next attack for the impact."""

import json
import sys
from pathlib import Path


def check(rows):
    selected = target = before = hit = None
    for row in rows:
        if row.get("event") == "requested_stunt_confirm" and row.get("stunt") == 5501:
            if row["actor"] == 1001:
                selected = row["rage_before"]
        if selected is None:
            continue
        if row.get("event") == "requested_stunt_target_confirm" and row.get("stunt") == 5501:
            target = row["target"]
        actors = row.get("actors", [])
        source = next((a for a in actors if a["record_id"] == 1001), None)
        enemy = next((a for a in actors if a["actor"] == target and not a["player"]), None)
        if not source or not enemy:
            continue
        if before is None:
            before = enemy["hp"]
        if source["animation"].upper() == "T01":
            if source["rage"] != selected - 10:
                raise ValueError("unexpected flying arrow cost")
            if enemy["hp"] < before:
                hit = enemy["hp"]
        elif hit is not None:
            return f"T01: rage {selected}->{selected-10}, target HP {before}->{hit}, restored {source['animation']}"
        elif source["turn_count"] and source["rage"] == selected - 10 and not row.get("target_active"):
            raise ValueError("spent rage without a T01 hit")
    raise ValueError("missing flying arrow selection, hit or recovery")


if __name__ == "__main__":
    with Path(sys.argv[1]).open(encoding="utf-8") as stream:
        print(check(json.loads(line) for line in stream if line.strip()))
