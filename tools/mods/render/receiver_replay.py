"""Observe a real field camera sweep outside the fixed M01 combat route."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys

MODS = Path(__file__).resolve().parents[1]
ROOT = MODS.parents[1]


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def sweep(args):
    sys.path.insert(0, str(MODS / "combat"))
    from live import displays

    out = args.out
    require(not out.is_relative_to(ROOT) and not out.exists(), "use a fresh private output")
    files = json.loads((args.seal / "seal.json").read_bytes())["files"]
    for binary in (args.exe, args.exe.with_name("pal4_combat_host.dll")):
        require(digest(binary) == files["windows/" + binary.name]["sha256"], "player changed")
    slot = out / "private/save/0.dat"
    logs = out / "logs"
    slot.parent.mkdir(parents=True)
    logs.mkdir()
    original = digest(args.slot)
    shutil.copyfile(args.slot, slot)
    lock = digest(args.profile / "profile.lock")
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("PAL4_", "VK_", "SDL_"))}
    env.update(__COMPAT_LAYER="HIGHDPIAWARE", PAL4_TEST_DISPLAY="1", PAL4_MOD_ROOT=str(args.profile),
               PAL4_MOD_LOG=str(out / "hits.jsonl"))
    cmd = [args.exe, "--hidden", "--data", args.data, "--logs", logs, "--save-root", out / "private",
           "--load-slot", 0, "--test-game-seed", 1, "--test-scene-camera-sweep", "--test-seconds", 125,
           "--audio-backend", "null", "--width", 1280, "--height", 720]
    if args.ui:
        cmd += ["--rmlui-data", args.ui]
    launch = dict(slot=original, lock=lock, cmd=list(map(str, cmd)), monitors=displays())
    (out / "launch.json").write_text(json.dumps(launch, ensure_ascii=False, indent=2), encoding="utf8")
    with (out / "stdout.txt").open("wb") as stdout, (out / "stderr.txt").open("wb") as stderr:
        subprocess.run(launch["cmd"], cwd=ROOT, env=env, stdout=stdout, stderr=stderr, timeout=180, check=True)
    require(digest(args.slot) == digest(slot) == original, "slot changed")
    require(digest(args.profile / "profile.lock") == lock, "profile changed")
    text = (logs / "runtime.log").read_text("utf8", errors="replace")
    require("test scene camera sweep complete" in text and "first_runtime_failure=" not in text, "incomplete sweep")
    rows = [json.loads(line) for line in (logs / "test-scene-camera-sweep.jsonl").read_bytes().splitlines()]
    steps = {r["step"]: r for r in rows}
    require(set(steps) == set(range(73)), "missing camera steps")
    for i in range(1, 73):
        require(abs(math.remainder(steps[i]["yaw"] - steps[i-1]["yaw"], 360) - 5) < .11, "unexpected yaw")
    print("sweep completed", original, lock, flush=True)
    check = MODS / "examples/points/verify_receivers.py"
    subprocess.run([sys.executable, "-B", check, out / "stderr.txt", "--mode", args.mode, "--shadow"], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("exe", "profile", "out", "data", "ui", "slot", "seal"):
        parser.add_argument("--" + key, type=lambda s: Path(s).resolve(), required=key != "ui")
    parser.add_argument("--mode", choices=("query", "raster", "fallback"), required=True)
    sweep(parser.parse_args())
