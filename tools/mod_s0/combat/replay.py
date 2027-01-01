"""Run the original-data actor contract twice and compare physical attacks."""
import argparse
import datetime as dt
import difflib
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import subprocess


def fields(line):
    result = {}
    for pair in line.split()[2:]:
        key, value = pair.split("=", 1)
        if key == "case":
            result[key] = value
        elif key in ("main", "secondary"):
            result[key] = float(value)
            if not math.isfinite(result[key]):
                raise ValueError(f"non-finite {key}")
        else:
            result[key] = int(value)
    return result


def parse(trace):
    vectors = []
    current = None
    for line in trace.splitlines():
        if line.startswith("s0-combat begin "):
            if current is not None:
                raise ValueError("nested combat capture")
            current = dict(fields(line), rng=[])
        elif current is None:
            continue
        elif line.startswith("normal-attack rng "):
            current["rng"].append(fields(line))
        elif line.startswith("normal-attack damage "):
            if "main" in current:
                raise ValueError("multiple damage calculations")
            current.update(fields(line))
        elif line.startswith("s0-combat end "):
            current.update(fields(line))
            vectors.append(current)
            current = None
    if current is not None or [v["case"] for v in vectors] != ["hit", "c2_blocked"]:
        raise ValueError("expected exactly one hit and one C2 capture")
    return vectors


def validate(vectors):
    hit, blocked = vectors
    for v in vectors:
        if (v["kind"], v["mode"], v["ae_physical_attack"], v["miss"], v["fend"]) != (0, 1, 1, 0, 0):
            raise ValueError("unexpected attack branch, mode or event counts")
        if v["source"] == v["target"] or v["main"] > -1 or "secondary" not in v:
            raise ValueError("invalid attack participants or damage")
        if not 0 < len(v["rng"]) == v["samples"]:
            raise ValueError("missing or excessive formula draws")
        if any((draw["source"], draw["target"]) != (v["source"], v["target"]) for draw in v["rng"]):
            raise ValueError("formula RNG participant mismatch")
        if not v["reflection_blocked"] or v["reflected_hp_loss"] or v["attacker_hp_before"] != v["attacker_hp_after"]:
            raise ValueError("unexpected reflection")
    if hit["target_hp_after"] != hit["target_hp_before"] + math.trunc(hit["main"]) or hit["wounded"] != 1:
        raise ValueError("normal hit did not wound once")
    if blocked["target_hp_before"] != blocked["target_hp_after"] or blocked["wounded"]:
        raise ValueError("C2 failed to block HP loss")
    for key in ("seed", "source", "target", "target_hp_before", "main", "secondary", "rng"):
        if hit[key] != blocked[key]:
            raise ValueError(f"fixture mismatch: {key}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("gamedata", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--baseline", type=Path, help="compare both runs with a known vector")
    args = parser.parse_args()
    exe = args.exe.resolve(strict=True)
    data = args.gamedata.resolve(strict=True)
    out = args.output
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, PAL4_MOD_S0_COMBAT="1", PAL4_TRACE_NORMAL_ATTACK="1")
    meta = dict(started=dt.datetime.now(dt.timezone.utc).isoformat(),
                host=platform.platform(), machine=platform.machine(),
                exe=str(exe), sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),
                gamedata=str(data), status="incomplete")

    def save(name, data):
        content = json.dumps(data, indent=2, sort_keys=True) + "\n"
        (out / name).write_text(content, encoding="utf-8")
        return content.splitlines(True)

    save("run.json", meta)
    runs = []
    for index in (1, 2):
        result = subprocess.run([str(exe), str(data)], capture_output=True, env=env, timeout=180)
        (out / f"trace-{index}.log").write_bytes(result.stderr)
        (out / f"stdout-{index}.log").write_bytes(result.stdout)
        result.check_returncode()
        vectors = parse(result.stderr.decode("utf-8", errors="replace"))
        runs.append(save(f"vectors-{index}.json", vectors))
    diff = "".join(difflib.unified_diff(*runs, fromfile="run-1", tofile="run-2"))
    (out / "vectors.diff").write_text(diff, encoding="utf-8")
    if diff:
        save("run.json", dict(meta, status="different"))
        raise SystemExit(diff)
    validate(vectors)
    if args.baseline:
        expected = json.loads(args.baseline.read_text(encoding="utf-8"))
        if expected != vectors:
            diff = "".join(difflib.unified_diff(
                json.dumps(expected, indent=2, sort_keys=True).splitlines(True),
                json.dumps(vectors, indent=2, sort_keys=True).splitlines(True),
                fromfile=str(args.baseline), tofile="run-1"))
            (out / "baseline.diff").write_text(diff, encoding="utf-8")
            save("run.json", dict(meta, status="baseline-mismatch"))
            raise SystemExit(diff)
        meta["baseline"] = str(args.baseline)
    save("run.json", dict(meta, status="matched"))
    print(f"Matched two original-data runs (hit, c2_blocked): {out}")


if __name__ == "__main__":
    main()
