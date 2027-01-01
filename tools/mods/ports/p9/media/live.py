"""Private VK probes; no writes to the original save, settings or installation."""
import argparse
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

from fixture import TOOLS, require
sys.path.insert(0, str(TOOLS/"story"))
from voyage import displays, launch, REPO


def story(a):
    route = REPO/"game/tests/routes/vk_story_fixtures"
    args = ["--route", route/"opening_inputs.txt",
            "--route-waypoints", route/"m01_cave_memory_near_waypoints.txt",
            "--test-route-camera-relative", "--test-combat-inputs", "--test-combat-seed", 1,
            "--test-combat-normal", "--test-combat-input-interval", 3,
            "--test-seconds", 160, "--test-position-scene", "M01/1",
            "--test-position", 440.653, -65, -780.273, "--test-combat-policy", "m01-first",
            "--test-chapter-story", "--test-story-speed-10x", "--test-combat-speed-10x"]
    launch(a.exe, a.data, a.slot, a.profile, a.out, 'story node step=2 op="wait"',
           route=args, env_extra={"SDL_AUDIODRIVER": "dummy"})
    log = "\n".join(p.read_text("utf8", errors="replace") for p in
                    (a.out/"logs/runtime.log", a.out/"stderr.log", a.out/"stdout.log"))
    for marker in ("presentation mounted layers=1 layouts=1 voices=1 movies=1",
                   "presentation layout document=scenariodialog.rml control=EditDialog",
                   'story node step=0 op="dialogue"', 'story node step=1 op="dialogue"',
                   "presentation voice duplicate id=p9_probe"):
        require(marker in log, "missing "+marker)
    require(len(re.findall(r"presentation voice owner=demo.media id=p9_probe handle=[1-9]\d*", log)) == 1, "voice handle")
    require("audio mixer sound failed=" not in log and "presentation disabled:" not in log, "SDL or presentation failure")
    print("PASS M01 RML layout and empty voice id / dedup", a.out)


def gallery(a):
    # Use a valid private pal4.set as a binary XML template, never in place.
    seed = bytearray(a.settings.read_bytes())
    require(len(seed)>601 and struct.unpack_from("<I",seed)[0]==5, "need a private PAL4 v5 settings template")
    struct.pack_into("<I",seed,24,1)
    private = a.out/"private"
    logs = a.out/"logs"
    private.mkdir(parents=True)
    logs.mkdir()
    (private/"pal4.set").write_bytes(seed)
    env = {k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_", "SDL_", "VK_"))}
    env.update(__COMPAT_LAYER="HIGHDPIAWARE", PAL4_TEST_DISPLAY="1", PAL4_MOD_ROOT=str(a.profile),
               PAL4_MOD_LOG=str(a.out/"hits.jsonl"), SDL_AUDIODRIVER="dummy")
    command = list(map(str,[a.exe, "--hidden", "--test-movie-title-input", "--data", a.data,
                           "--save-root", private, "--logs", logs, "--audio-backend", "null"]))
    with (a.out/"output.log").open("wb") as f:
        (a.out/"receipt.json").write_text(json.dumps(dict(monitors=displays(),command=command)), "utf8")
        subprocess.run(command, cwd=REPO, env=env, stdout=f, stderr=subprocess.STDOUT, timeout=100, check=True)
    log = (logs/"runtime.log").read_text("utf8",errors="replace")
    for marker in ("desktop=3840x2160", "saved_display_restore=skipped",
                   "test Movie SDL unlock, decoded playback, gallery return and title close passed"):
        require(marker in log, "missing "+marker)
    require(log.count("presentation movie stock=pal4a.bik codec=mp4 member=movies/chart.mp4")==2 and
            "presentation movie decode fallback" not in log, "not two decoded MP4 runs")
    print("PASS existing Movie gallery input: MP4 twice", a.out)


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    for name in ("exe", "data", "profile", "out"):
        parser.add_argument("--"+name, type=lambda p:Path(p).resolve(), required=True)
    inputs = parser.add_mutually_exclusive_group(required=True)
    inputs.add_argument("--slot", type=Path)
    inputs.add_argument("--settings", type=Path)
    args = parser.parse_args()
    require(not args.out.exists() and not args.out.is_relative_to(REPO), "fresh private output required")
    (story if args.slot else gallery)(args)
