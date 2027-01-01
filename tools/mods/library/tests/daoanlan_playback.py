"""Probe signed VK packages in one real host session; no RW binary or player launch."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

AUTO = "daoanlan.auto_story"
SPEED = "daoanlan.super_speed"
MOVE = "@engine/player::moveSpeed(i32)->i32"
AUTO_API = "pal4.rules.dialogue"


def read(path):
    return json.loads(path.read_bytes())


def steps(folder):
    profile = read(folder / "profile.json")
    if set(profile["enabled"]) != {AUTO, SPEED} or profile.get("settings"):
        raise ValueError("use pal4.base with both packages at their signed defaults and no other extension")
    sequence = []

    def send(command, **expected):
        sequence.append((command, expected))

    def activate(name, ids, settings=None):
        data = dict(base=profile["base"], enabled=ids)
        if settings:
            data["settings"] = settings
        send(dict(op="activate", profile=data, request=name), active=True)

    def speed(n, expected):
        send(dict(op="engine.call", key=MOVE, value=n), result=expected)

    def ui(owner, method, number, result):
        send(dict(op="ui.action", owner=owner, handler=method, value=number), result=result)

    def advance(ms, expected, *, finished=1, last=1, speaking=0, voiced=1):
        send(dict(op="service.json", api=AUTO_API, handler="advancePage", version="^1.0.0",
                  value=dict(page=0, length=10, finished=finished, last=last, voiced=voiced,
                             speaking=speaking, elapsedMs=ms)), result={"confirm": expected}, fallback=False)

    send(dict(op="activate", request="locked", profile=profile, lock=read(folder / "profile.lock")), active=True)
    speed(169900, 254850)
    speed(67960, 101940)
    speed(0, 0)
    send(dict(op="engine.call", key="@engine/script::waitMs(i32)->i32", value=2500), result=2500)
    advance(399, 0, finished=0)
    advance(400, 1, finished=0, speaking=1)
    advance(1449, 0, voiced=0)
    advance(1450, 1, voiced=0)
    advance(30000, 0, speaking=1)
    advance(30000, 1, speaking=1, last=0)
    advance(30000, 1)
    ui(AUTO, "playback", 0, 0)
    advance(4000, 0, finished=0)
    advance(4000, 0)
    ui(AUTO, "playback", 1, 1)
    advance(4000, 1)
    for mode in (125, 150, 200, 300, 400, 510, 1020):
        ui(SPEED, "speedMode", mode, mode)
        for base in (67960, 169900, 254850):
            speed(base, mode*1000 if mode >= 510 else (base*mode + 50)//100)
        speed(0, 0)
    ui(SPEED, "speedMode", 175, -1)
    speed(169900, 1020000)
    ui(SPEED, "speedPower", 0, 0)
    speed(169900, 169900)
    ui(SPEED, "speedMode", 125, 125)
    speed(169900, 169900)
    ui(SPEED, "speedPower", 1, 125)
    speed(169900, 212375)
    speed(10000000, 10000000)
    activate("dialogue", [AUTO], {AUTO: {"enabled": False}})
    speed(169900, 169900)
    advance(9999, 0)
    activate("speed", [SPEED], {SPEED: {"speed": 510}})
    speed(169900, 510000)
    activate("detached", [])
    speed(169900, 169900)
    activate("return", [SPEED, AUTO])
    speed(169900, 254850)
    advance(4000, 1)
    return sequence


def check_source():
    root = Path(__file__).resolve().parents[1]
    catalog = read(root / "sources.json")["entries"]
    hits = []
    for package in (AUTO, SPEED):
        project = root / package
        data = read(project / "mod.json")
        original = catalog[package]
        origin = data.get("origin",data)
        if (data["id"] != package or origin["id"] != package or
                any(data[k] != original[k] for k in ("author","name")) or
                origin["version"] != original["version"] or
                ("origin" in data and any(origin[k] != original[k] for k in ("sha256","sourceKey","author")))):
            raise ValueError("catalog mismatch: " + package)
        for key, name in data["resources"].items():
            if not key.startswith("ui/panels/"):
                continue
            panel = read(project / name)
            for c in panel["controls"]:
                if c["action"] not in data["provides"]["ui.actions"]["methods"] or c.get("bindings"):
                    raise ValueError(c)
                x, y, w, h = (c[k] for k in ("x", "y", "width", "height"))
                if x < 0 or y < 48 or x+w > 800 or y+h > 600 or w < 48 or h < 40:
                    raise ValueError(c)
                if any(x < r and l < x+w and y < b and t < y+h for l,t,r,b in hits):
                    raise ValueError("overlapping control: " + c["id"])
                hits.append((x,y,x+w,y+h))
    hook, = read(root / SPEED / "mod.json")["hooks"]
    digest = hashlib.sha256(("pal4.engine.v1:" + MOVE).encode()).hexdigest()
    if hook["target"] != MOVE or hook["fingerprint"] != digest:
        raise ValueError("unexpected engine ABI")
    print("PASS catalog identity, movement fingerprint and UI rectangles (source only)")


def run(host, folder):
    sequence = steps(folder)
    lines = "".join(json.dumps(cmd)+"\n" for cmd, _ in sequence)
    result = subprocess.run([host, "session", folder / "library", folder / "trust.json"],
                            input=lines.encode(), capture_output=True, timeout=90, check=True)
    ready, *answers = map(json.loads, result.stdout.splitlines())
    if ready.get("data") != {"protocol": 1} or len(answers) != len(sequence):
        raise ValueError("incomplete host session")
    for (cmd, expected), reply in zip(sequence, answers):
        if not reply["ok"] or any(reply["data"].get(k) != v for k, v in expected.items()):
            raise ValueError((cmd["op"], cmd.get("handler"), expected, str(reply)[:1000]))
    print(f"PASS {len(sequence)} signed requests: page, voice, toggles, movement presets, disable and reattach")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path)
    parser.add_argument("--profile", type=Path)
    parser.add_argument("--base", type=Path, help="create --profile from this base and --dist first")
    parser.add_argument("--dist", type=Path)
    args = parser.parse_args()
    if bool(args.host) != bool(args.profile):
        parser.error("--host and --profile are a pair")
    if bool(args.base) != bool(args.dist) or (args.base and not args.host):
        parser.error("provide --host --profile --base --dist to create a fresh profile")
    check_source()
    if args.base:
        sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
        from assemble import profile
        profile(args.host, args.base, args.dist, args.profile, [AUTO, SPEED])
    if args.host:
        run(args.host, args.profile)
