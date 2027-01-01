"""Read completed services/live.py sessions; never launches the player."""
import argparse
import json
import math
from pathlib import Path


def check(ok, source, reason):
    if not ok:
        raise ValueError(f"{source}: {reason}")


def verify(sets, output, name):
    plan = json.loads((sets / name / "plan.json").read_bytes())
    digest = plan["lockSha256"]
    enabled = plan["lock"]["resources"].get("actors/wardrobe") == "demo.costume"
    check(enabled == (name in {"costume", "four", "chain"}), name, "unexpected costume selection")
    session = output / name
    root = session / "player-001"
    preview = json.loads((root / "preview.json").read_bytes())
    check(preview["lock"] == digest, root, "preview lock mismatch")
    receipt = json.loads((session / "hit.json").read_bytes())
    hits = [json.loads(line) for line in (root / "hits.jsonl").read_bytes().splitlines()]
    check(any(item["event"] == "hit" and item["runId"] == receipt["runId"]
              and item["lock"] == digest for item in hits), root, "missing matching encounter")
    path = root / "actor-draw.jsonl"
    bodies = {}
    for line, raw in enumerate(path.read_bytes().splitlines(), 1):
        row = json.loads(raw)
        source = f"{path}:{line}"
        model, action, context = row["model"], row["action"], row["context"]
        check(row["event"] == "native.draw" and model and row["atomic"] >= 0, source, "invalid draw")
        target = model in {"101", "102"}
        applied = enabled and target
        check(row["owner"] == ("demo.costume" if applied else "")
              and row["lock"] == (digest if applied else "")
              and (row["generation"] > 0 if applied else row["generation"] == 0)
              and row["posed"] is applied, source, "wrong owner, generation, lock or pose")
        tint = [1, 1, 1]
        if applied and not row["shadow"]:
            tint = [.42, .82, 1]
            if model == "101" and action == "C01":
                tint[1] *= .9
        check(len(row["tint"]) == 3 and all(math.isclose(a, b, abs_tol=1e-6)
              for a, b in zip(row["tint"], tint)), source, "wrong tint")
        if target and not row["shadow"]:
            bodies.setdefault(context, set()).add((model, action, row["prepared"]))
    check(bodies, path, "no target body submitted")
    print(json.dumps(dict(name=name, lock=digest, frame=receipt["frame"], enabled=enabled,
                          bodies={key: sorted(rows) for key, rows in bodies.items()})))
    return set(bodies)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sets", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--names", nargs="+", choices=["classic", "four", "chain", "costume", "restored"],
                        default=["classic", "four", "chain"])
    parser.add_argument("--require", nargs="+", default=[],
                        choices=["scene", "story", "dialogue", "combat"])
    args = parser.parse_args()
    for profile in args.names:
        missing = set(args.require) - verify(args.sets, args.output, profile)
        check(not missing, profile, f"missing body contexts: {sorted(missing)}")
