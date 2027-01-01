"""PC private test; terminal gates on actual presented frames, not simulated geometry."""
import argparse
import json
import math
from pathlib import Path
import re
import sys
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), str(HERE.parents[2] / "dev")]
from flight import MapSession, check
from player import Player, atomic, require
from visual import observe


def plan(root, case):
    root = (root / case).resolve()
    return dict(root=str(root), digest=json.loads((root / "apply.json").read_bytes())["lockSha256"])


def shot(player, folder, **when):
    result = observe(player, folder, True, {"when": when, "timeoutMs": 70000})
    print(folder.name, result["frame"], result["scene"], result["visual"]["camera"], flush=True)
    return dict(frame=result["frame"], camera=result["visual"]["camera"], actor=result["visual"].get("actor"),
                scene=result["scene"], image=result["image"])


def eye(opts):
    folder = opts.out / "observer"
    folder.mkdir()
    player = Player(folder, opts.exe, opts.data, opts.eye_slot, inspection=True)
    frames = []
    try:
        base = plan(opts.packages, "base")
        status = player.start(base)
        for case in ("base", "views", "base"):
            candidate = plan(opts.packages, case)
            if frames:
                status = player.send("apply", root=candidate["root"], expectedGeneration=status["generation"])
            require(candidate["digest"] == status["lockSha256"], "observer.lock", case)
            frames.append(shot(player, folder, camera=True, state=1, ready=True, waiting=False, hud=True))
        original, first, restored = [r["camera"] for r in frames]
        feet = frames[1]["actor"]["position"]
        x, y, z = [v - p for v, p in zip(first["eye"], feet)]
        require(30 < y < 240 and math.hypot(x,z) < 100, "observer.anchor",
                "Eye is not attached to the sampled player", eye=first["eye"], feet=feet)
        require(original["window"] == restored["window"] != first["window"] and
                original["eye"] != first["eye"] and math.isclose(first["window"][0], math.tan(math.radians(46)), abs_tol=.001),
                "observer.camera", "Expected the signed projection and restoration")
        trace = (player.root / "logs/runtime.log").read_text("utf8", errors="replace")
        match = re.search(r"view/observer bind slot=\d+ bone=([1-9]\d*) mask=([1-9]\d*)/(\d+)", trace)
        require(match and int(match[2]) < int(match[3]) and "view/observer release" in trace and
                "view/observer mask submitted" in trace and
                "view/observer fallback" not in trace, "observer.visibility", "Expected a partial mask, pose and release")
        player.verify_inputs()
        atomic(folder / "receipt.json", frames)
    finally:
        player.close()


def flight(opts, case):
    folder = opts.out / case
    candidate = plan(opts.packages, case)
    player = MapSession(folder, opts, candidate)
    frames = {}
    try:
        status = player.send("status")
        require(status["lockSha256"] == candidate["digest"], "flight.lock", case)
        resources = status["lock"]["resources"]
        if case == "missing":
            require("view/observer" in resources and "view/modal" not in resources, "flight.plan",
                    "Expected an extension profile with no modal resource")
        player.check_display()
        frames["start"] = shot(player, folder, ready=True, world="M13", camera=True)
        for i in range(8):
            now = shot(player, folder, state=11, map=True, waiting=True, flying=True, destination=18)
            frames["air" + str(i)] = now
            if case in ("base", "missing"):
                require(now["camera"] is None, "flight.base", "Original map should not submit a scene camera")
                break
            require(now["camera"] and now["camera"]["source"] == "stage", "flight.camera", "Expected modal submission")
            first = frames["air0"]
            if now["scene"]["marker"] != first["scene"]["marker"]:
                require(now["camera"]["eye"] != first["camera"]["eye"], "flight.travel", "Camera did not travel")
                require(first["scene"].get("pending") and now["scene"].get("pending") == first["scene"]["pending"],
                        "flight.wait", "CSB wait changed")
                break
        else:
            raise AssertionError("No marker movement observed")
        frames["arrival"] = shot(player, folder, state=1, world="Q04", name="Q04C", ready=True, camera=True, map=False)
        require(frames["arrival"]["camera"]["source"] == "scene", "flight.release", "Modal camera leaked")
        trace = (player.root / "logs/runtime.log").read_text("utf8", errors="replace")
        if case == "quick":
            status = player.send("status")
            hits = status["engineHits"]
            require(not status["engineFailures"] and any("9c46416e04716c7b" in key and 2 <= hit["count"] <= 10
                    for key, hit in hits.items()), "flight.quick", "Expected short route via native flight-step hook", hits=hits)
        if case in ("views", "quick"):
            require("view/modal submit destination=18" in trace and trace.count("view/modal release")==1 and
                    "view/modal fallback" not in trace, "flight.render", "Expected independent renderer and release")
            with Image.open(frames["air0"]["image"]) as image:
                require(image.convert("RGB").getcolors(40) is None, "flight.clear", "Expected rendered geometry")
        else:
            require("view/modal submit" not in trace and "view/modal release" not in trace, "flight.absent",
                    "Unexpected modal submission without resource")
        atomic(folder / "receipt.json", frames)
    finally:
        player.close()
    check(player.root)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("exe", "data", "packages", "slot", "eye-slot", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    parser.add_argument("--case", choices=("all", "eye", "views", "base", "missing", "quick"), default="all")
    opts = parser.parse_args()
    opts.out = opts.out.resolve()
    opts.out.mkdir(parents=True, exist_ok=False)
    if opts.case in ("all", "eye"):
        eye(opts)
    for name in ("views", "base", "missing", "quick"):
        if opts.case == "all" and name in ("missing", "quick") and not (opts.packages / name).exists():
            continue
        if opts.case in ("all", name):
            flight(opts, name)
