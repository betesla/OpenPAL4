"""Bundle private QA DATs; validate and summarize recorded present timestamps.

Input TSV: name (without the suite prefix), world, area, logical, mode, seconds,
dat (absolute or relative to the TSV). Battle: COMBATWORLD, e.g. M01, M01.
No connection to a console, player profile or production launcher.
"""
from pathlib import Path
import argparse
from bisect import bisect_left, bisect_right
import csv
import hashlib
import io
import json
import math
import re

from timing import summarize


def valid_name(value):
    return (re.fullmatch(r"[a-z0-9_-]{1,32}", value) and "--" not in value
            and value not in {"request", "plan", "status"})


WALK = ("walk", "walkprof", "walklow", "walkflat")


def worst_walk_window(ticks, hz, start, finish):
    """Slowest full sliding second in active play. Never include post-route idle."""
    left, right = bisect_left(ticks, start), bisect_right(ticks, finish)
    candidates = ((bisect_right(ticks, t + hz, i + 1, right) - i - 1, t)
                  for i, t in enumerate(ticks[left:right], left)
                  if t + hz <= ticks[right - 1])
    worst = min(candidates, default=None)
    if worst is None:
        raise ValueError("walk has no full second")
    return {"count": worst[0], "start_tick": worst[1], "end_tick": worst[1] + hz}


def walk_route(path):
    if not 0 < path.stat().st_size <= 16384:
        raise ValueError("invalid walk route size")
    data = path.read_bytes()
    rows = data.decode("ascii").splitlines()
    holds = 0
    for line in rows:
        x, z, hold = line.split()
        if (len(line) > 96 or hold not in ("0", "1") or
                any(not abs(float(v)) <= 100000 or "_" in v for v in (x, z))):
            raise ValueError("invalid walk waypoint")
        holds += int(hold)
    if not 2 <= len(rows) <= 128 or not holds:
        raise ValueError("missing walk route or sweep")
    return data, len(rows), holds


SCREEN_MODES = ("move", "story", "battle")


def screening(mode, seconds):
    return seconds == 9 and mode in SCREEN_MODES


def pack(suite, source, out, route=None, *, quick=False):
    if not valid_name(suite) or suite.endswith("-"):
        raise ValueError("invalid suite")
    names, ranges = set(), {}
    content = bytearray()
    table, plan = [], []
    walking = False
    with source.open(encoding="utf-8-sig", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            label = row["name"]
            name = suite + "--" + label
            world, area, logical, mode = (row[k] for k in ("world", "area", "logical", "mode"))
            seconds = int(row["seconds"])
            shadows = row.get("shadows", "")
            if shadows not in ("", "original"):
                raise ValueError("invalid shadow preset: " + name)
            if (not valid_name(label) or label.startswith("-") or len(name) > 32 or name in names
                    or not all(re.fullmatch("[A-Z0-9_]{1,16}", v) for v in (world, area, logical))
                    or mode not in ("move", "still", "story", "battle", "gate", *WALK)
                    or (mode in WALK and (world, area, logical) != ("Q02",)*3)
                    or (mode == "gate" and ((world, area, logical) != ("M19", "1", "1") or seconds > 60))
                    or (mode == "battle") != (world == "COMBATWORLD")
                    or (mode == "battle" and logical != area)
                    or not (screening(mode, seconds) or (31 if mode == "move" else 23) <= seconds <= 600)):
                raise ValueError("invalid survey case: " + name)
            # Validate the original duration before shortening it. Leave
            # navigation routes and fixed-view control cases untouched.
            if quick and mode in SCREEN_MODES:
                seconds = 9
            names.add(name)
            walking |= mode in WALK
            path = source.parent / row["dat"]
            if path.suffix.lower() != ".dat" or not 0 < path.stat().st_size <= 8 * 1024**2:
                raise ValueError("bad private DAT: " + name)
            data = path.read_bytes()
            digest = hashlib.sha256(data).hexdigest()
            if digest not in ranges:
                ranges[digest] = len(content)
                content.extend(data)
            if len(content) > 512 * 1024**2 or len(names) > 512:
                raise ValueError("split this survey")
            table.append(f"{name} {world} {area} {logical} {mode} {seconds} "
                         f"{ranges[digest]} {len(data)} {digest}" + (" original" if shadows else "") + "\n")
            plan.append("run " + name + "\n")
    if not plan:
        raise ValueError("empty survey")
    if route is not None and not walking:
        raise ValueError("unexpected route without walk")
    if walking:
        path = route if route is not None else source.with_name(suite + ".route")
        route_bytes, _, _ = walk_route(path)
    out.mkdir(parents=True, exist_ok=False)
    if walking:
        (out / (suite + ".route")).write_bytes(route_bytes)
    (out / (suite + ".bin")).write_bytes(content)
    (out / (suite + ".txt")).write_bytes("".join(table).encode("ascii"))
    (out / "plan.txt").write_bytes("".join(plan).encode("ascii"))


def _fields(items):
    pairs = [pair.split("=", 1) for pair in items]
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("duplicate evidence field")
    return result


def read_bundle(index, bundle):
    rows = {}
    for line in index.splitlines():
        name, world, area, logical, mode, seconds, offset, size, digest, *preset = line.split()
        if preset and preset != ["original"]:
            raise ValueError("invalid shadow preset: " + name)
        if name in rows:
            raise ValueError("duplicate survey row")
        rows[name] = (world, area, logical, mode, int(seconds), digest, bool(preset))
    stream = io.StringIO(bundle)
    seen = set()
    while True:
        header = stream.readline()
        if not header:
            return
        marker, name, count, operation = header.split()
        if marker != "begin" or name not in rows or name in seen or not 2 <= int(count) < 65536:
            raise ValueError("unknown, duplicate or malformed trial")
        seen.add(name)
        world, area, logical, mode, seconds, digest, explicit = rows[name]
        tag, key, *values = stream.readline().split()
        proof = _fields(values)
        quick = screening(mode, seconds)
        if proof.get("screening") != ("9" if quick else None):
            raise ValueError(name + " timing protocol mismatch")
        expected = "original" if explicit or mode in WALK else "off"
        # Historical nine-column runs did not record a shadow field.
        if (explicit or "shadows" in proof) and proof.get("shadows") != expected:
            raise ValueError(name + " shadow preset mismatch")
        if (tag != "survey" or key != name or proof.get("viewport") != "1280x720" or
                int(proof["verified_frames"]) <= 1 or
                [proof[k] for k in ("world", "area", "logical", "mode", "dat")] !=
                [world, area, logical, mode, digest]):
            raise ValueError(name + " target or DAT mismatch")
        if "storm_frames" in proof or "control_restored" in proof:
            if ((mode, world, area, logical) != ("move", "M11", "1", "1") or
                    not 0 < int(proof.get("storm_frames", 0)) < int(proof["verified_frames"]) or
                    proof.get("control_restored") != "1"):
                raise ValueError(name + " invalid sandstorm or lost control")
        if mode == "move":
            tag, *values = stream.readline().split()
            camera = _fields(values)
            right, left = float(camera["right_rad"]), float(camera["left_rad"])
            if (tag != "camera_sweep" or not (abs(right) > .25 and abs(left) > .25 and right * left < 0)
                    or min(int(camera[k]) for k in ("right_frames", "left_frames")) < 2):
                raise ValueError(name + " blocked camera")
            proof.update(camera)
        elif mode in WALK:
            tag, *values = stream.readline().split()
            walk = _fields(values)
            if mode in ("walklow", "walkflat"):
                lo, hi = (6, 16) if mode == "walklow" else (-5, 5)
                if not lo <= float(walk.get("pitch_min", "nan")) <= float(walk.get("pitch_max", "nan")) <= hi:
                    raise ValueError(name + " invalid walk pitch")
            total, holds, turns, moving, n = (int(walk[k]) for k in ("targets", "holds", "turns", "moving", "samples"))
            yaw = float(walk["walk_rad"])
            if (tag != "walk_route" or (world, area, logical) != ("Q02",)*3 or
                    not 2 <= total <= 128 or not 1 <= holds == turns <= total or
                    not 0 < moving < n or n != int(proof["verified_frames"]) or
                    not math.isfinite(yaw) or abs(yaw) < .05 or
                    not re.fullmatch("[a-f0-9]{64}", walk["route_sha256"])):
                raise ValueError(name + " incomplete walk route")
            proof.update(walk)
        elif mode == "gate":
            tag, *values = stream.readline().split()
            gate = _fields(values)
            down, up = int(gate["descents"]), int(gate["ascents"])
            if (tag != "gate_walk" or (world, area, logical) != ("M19", "1", "1")
                    or not 1 <= down <= up <= down + 1 or not 1 < int(gate["samples"]) <= 4096
                    or abs(int(gate["samples"]) - int(proof["verified_frames"])) > 2):
                raise ValueError(name + " incomplete gate route")
            proof.update(gate)
        elif mode == "story":
            tag, *values = stream.readline().split()
            story = _fields(values)
            if (tag != "story_trial" or story["camera_only"] != "1" or story["ready"] != "1"
                    or int(story["pose_changes"]) <= 0):
                raise ValueError(name + " no camera track")
            proof.update(story)
        if stream.readline().strip() != "ticks":
            raise ValueError(name + " missing ticks")
        samples = "".join(stream.readline() for _ in range(int(count) + 1))
        if stream.readline().strip() != "end " + name:
            raise ValueError(name + " incomplete trace")
        (hz, first), *times = [list(map(int, r.split())) for r in samples.splitlines()]
        if times[-1][0] < first + (seconds - 1) * hz:
            raise ValueError(name + " ended early")
        # A worker can finish presenting the first submitted scene just
        # before the main thread marks it. Pre-scene loading frames do not count.
        if abs(sum(t[0] >= first for t in times) - int(proof["verified_frames"])) > 1:
            raise ValueError(name + " viewport evidence does not cover the trace")
        windows = {"all": summarize(samples, 1 if quick else 5)}
        if quick and mode == "move":
            # The last release occurs a few frames after 7 s. Leave a
            # margin rather than crediting turning frames as idle frames.
            windows.update(sweep=summarize(samples, 1, 6), rest=summarize(samples, 7.25))
        elif quick:
            windows[mode] = summarize(samples, 1, 6)
        elif mode == "move":
            windows.update(sweep=summarize(samples, 5, 14), rest=summarize(samples, 22, 7))
        elif mode in WALK:
            finish = int(proof["finish"])
            if not first + 6*hz < finish <= times[-1][0] + hz:
                raise ValueError(name + " invalid walk completion")
            # Leave post-route idle frames in all, but not in the walk metric.
            end = next((i+1 for i,t in enumerate(times) if t[0]>=finish), len(times))
            windows["walk"] = summarize("\n".join(samples.splitlines()[:1+end]))
            windows["walk"]["worst_second"] = worst_walk_window(
                [t[0] for t in times], hz, first + 5*hz, finish)
        else:
            windows[mode] = summarize(samples, 5, 16)
        yield dict(name=name, operation_mode=int(operation), proof=proof,
                   windows=windows, from_first_scene=summarize(samples, 0), target_seconds=seconds), samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    group = commands.add_parser("pack")
    group.add_argument("suite")
    group.add_argument("source", type=Path)
    group.add_argument("out", type=Path)
    group.add_argument("--route", type=Path, help="Q02 walk route, defaults to <suite>.route beside TSV")
    group.add_argument("--quick", action="store_true", help="screen move, story and battle in 9 s each")
    group = commands.add_parser("report")
    group.add_argument("index", type=Path)
    group.add_argument("bundle", type=Path)
    args = parser.parse_args()
    if args.command == "pack":
        pack(args.suite, args.source, args.out, args.route, quick=args.quick)
    else:
        text = args.index.read_text(encoding="ascii")
        runs = [result for result, _ in read_bundle(text, args.bundle.read_text(encoding="ascii"))]
        for result in runs:
            proof = result["proof"]
            if proof["mode"] in WALK:
                data, count, holds = walk_route(args.index.with_suffix(".route"))
                if (proof["route_sha256"] != hashlib.sha256(data).hexdigest() or
                        (count, holds) != (int(proof["targets"]), int(proof["holds"]))):
                    raise ValueError("route mismatch: " + result["name"])
        if len(runs) != len(text.splitlines()):
            raise ValueError("incomplete survey")
        print(json.dumps(runs, indent=2))


if __name__ == "__main__":
    main()
