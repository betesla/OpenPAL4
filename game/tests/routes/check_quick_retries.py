"""Compare single-encounter VK runs without counting a timeout or escape as defeat."""

import argparse
import hashlib
import json
from pathlib import Path
import re


def actor_activity(observed, roster, trace):
    """Keep turn/AI evidence separate from HP loss (which can include status effects)."""
    stats = {a["actor"]: {"record_id": a["record_id"], "player": a["player"],
                          "max_turn": 0, "ai_choices": 0, "hp_lost": 0,
                          "entered_from_reserve": False} for a in roster}
    last = {a["actor"]: a for a in roster}
    for token in re.findall(r"^Combat AI action (\d+) ", trace, re.MULTILINE):
        if int(token) in stats:
            stats[int(token)]["ai_choices"] += 1
    for row in observed:
        if row.get("system_phase") not in (2, 3, 4, 5):
            continue
        for a in row.get("actors", []):
            key = a["actor"]
            if key not in stats or a["record_id"] != stats[key]["record_id"]:
                continue  # spawned or transformed enemy
            entry, prev = stats[key], last[key]
            entry["max_turn"] = max(entry["max_turn"], a["turn_count"])
            entry["hp_lost"] += max(0, prev["hp"] - a["hp"])
            if a["player"] and prev["facet_state"] == 0 and a["facet_state"] in (1, 2) and a["hp"] > 0:
                entry["entered_from_reserve"] = True
            last[key] = a
    return stats


def summarize(logs: Path):
    trace = (logs / "runtime.log").read_text(encoding="utf-8", errors="replace")
    encounters = re.findall(r"field encounter monster=(\S+) world=(\S+) story=(\d+)", trace)
    if len(encounters) != 1 or "first_runtime_failure=" in trace:
        raise ValueError("expected one field encounter without runtime errors")
    rows = [json.loads(line) for line in (logs / "combat-inputs.jsonl").read_bytes().splitlines()]
    observed = [row for row in rows if row.get("observation")]
    turns = [row for row in observed if row.get("system_phase") in (2, 3, 4, 5) and row["actors"]]
    if not turns or any(row["control_started"] or row["injected"] for row in turns):
        raise ValueError("missing automatic turns or manual intervention")
    if any(row.get("event") == "normal_choice_right_then_enter" for row in rows):
        raise ValueError("normal combat was selected")
    results = [row["result"] for row in rows if row.get("event") == "end_sequence"]
    if len(results) != 1:
        raise ValueError("missing or duplicated EndSequence")
    last = observed[-1]
    boundary = results[0], last["observation"], last.get("application_state_id")
    outcome = {
        (0, "game_over", 7): "defeat",
        (1, "scene_return", 1): "victory",
        (2, "scene_return", 1): "escape",
        # The victory-only input driver intentionally marks an escape incomplete.
        (2, "scene_return_incomplete", 1): "escape",
    }.get(boundary)
    if not outcome:
        raise ValueError(f"unexpected combat boundary: {boundary}")
    start = turns[0]
    roster = start["actors"]
    if not any(a["player"] for a in roster) or not any(not a["player"] for a in roster):
        raise ValueError("incomplete starting roster")
    # The terminal observation can come after the live actor roster is retired.
    hp = {a["actor"]: a["hp"] for row in observed for a in row.get("actors", [])}
    players = [hp[a["actor"]] for a in roster if a["player"]]
    if outcome == "defeat" and any(value > 0 for value in players):
        raise ValueError(f"Game Over without an observed party wipe: {players}")
    return {
        "encounter": encounters[0],
        "initial": [{k: a[k] for k in ("record_id", "player", "hp", "mp", "rage", "equipment_definitions")}
                    for a in roster],
        "seed": start["combat_seed"],
        "result": outcome,
        "activity": actor_activity(turns, roster, trace),
        "player_hp": players,
        "enemy_hp": [hp[a["actor"]] for a in roster if not a["player"]],
    }


def compare(runs):
    first = None
    results = []
    for save, logs in runs:
        row = summarize(logs)
        identity = hashlib.sha256(save.read_bytes()).hexdigest(), row["encounter"], row["initial"]
        if first is None:
            first = identity
        elif first != identity:
            raise ValueError(f"{logs}: different save, field monster or starting roster")
        results.append(row)
    if len(results) < 2:
        raise ValueError("at least two runs are required")
    return {"save_sha256": first[0], "distinct_seeds": len({r["seed"] for r in results}), "runs": results}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", nargs=2, action="append", required=True, type=Path, metavar=("DAT", "LOGS"))
    print(json.dumps(compare(parser.parse_args().run), indent=2))
