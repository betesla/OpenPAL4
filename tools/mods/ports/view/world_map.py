"""Prepare a private M13/1 -> Q04 run, or validate a finished run. Never launches the game."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

SLOT_SHA = "8bde8ba01c5b622a33db79e00c061c50be10ce907f77bd5bbd335775b0e06e06"


def prepare(out, slot):
    if hashlib.sha256(slot.read_bytes()).hexdigest() != SLOT_SHA:
        raise SystemExit("Expected the verified M13/1 checkpoint (pc-vk-gap-m13-patrol-r1/save/2.dat)")
    out.mkdir(parents=True, exist_ok=False)
    (out/"save").mkdir()
    (out/"logs").mkdir()
    shutil.copyfile(slot, out/"save/2.dat")
    (out/"route.txt").write_text("5000 0 0 0\n", encoding="ascii")
    (out/"waypoints.txt").write_text("scene 1\n-1995 4755\n", encoding="ascii")
    args = ["--hidden", "--save-root", str(out), "--logs", str(out/"logs"),
            "--width", "800", "--height", "600", "--audio-backend", "null",
            "--load-slot", "2", "--test-loaded-story", "90500",
            "--test-position-scene", "M13/1", "--test-position", "-1995", "-182", "4668",
            "--route", str(out/"route.txt"), "--route-waypoints", str(out/"waypoints.txt"),
            "--test-route-camera-relative", "--test-story-choice-index", "1",
            "--test-world-map-destination", "18", "--test-seconds", "35"]
    (out/"args.json").write_text(json.dumps(args, indent=2), encoding="ascii")
    print("Set PAL4_PC_LIVE_WAYPOINTS=1; append args.json to the VK player --data <gamedata> command.")


def check(out):
    logs = out/"logs"
    trace = (logs/"runtime.log").read_text(encoding="utf8", errors="replace")
    pos = 0
    for marker in ("save loaded slot=2 scene=M13/1", "EVF push world=M13 entry=void func1003()",
                   "test story choice SDL selection=1", "WorldMap opened from M13",
                   "test WorldMap SDL click destination=18", "test WorldMap SDL confirmation queued",
                   "WorldMap destination queued=Q04", "Loaded original arena resources Q04/Q04C"):
        found = trace.find(marker, pos)
        if found < 0:
            raise SystemExit("Missing or out of order: " + marker)
        pos = found + len(marker)
    if trace.count("WorldMap destination queued=") != 1:
        raise SystemExit("Expected exactly one arrival")
    for name in ("world-map.bmp", "world-map-flight.bmp"):
        if (logs/name).stat().st_size < 54:
            raise SystemExit("Missing capture: " + name)
    # Count samples while the app is actually in its map state. This includes prompt
    # and layout time; it is NOT the number of calls to WorldMapFlightStep.
    samples = 0
    with (logs/"route-inputs.jsonl").open(encoding="utf8") as stream:
        for line in stream:
            if json.loads(line).get("application_state_id") == 11:
                samples += 1
    print(json.dumps({"arrival":"Q04/Q04C", "queued":1, "mapSamples":samples,
                      "scope":"native route, not proof of hook execution"}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    command = parser.add_mutually_exclusive_group(required=True)
    command.add_argument("--slot", type=Path)
    command.add_argument("--check", action="store_true")
    opts = parser.parse_args()
    if opts.check:
        check(opts.out)
    else:
        prepare(opts.out.resolve(), opts.slot)
