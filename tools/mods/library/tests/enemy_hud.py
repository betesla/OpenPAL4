"""Source, signed-profile and optional private M01 HUD checks. No test-specific engine input."""
import argparse
from pathlib import Path
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT.parent)]
HUD = "aither.enemy_hud"
HIDE = "aither.hide_ui"
PAUSE = "aither.frame_pause"
MENU = "aither.battle_menu_beta"


def check(ok, why):
    if not ok:
        raise ValueError(why)


def digest(file):
    with file.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def read(file):
    return json.loads(file.read_bytes())


def source():
    from capability_hints import infer
    project = ROOT / HUD
    spec = read(project / "mod.json")
    check((spec["id"], spec["author"], spec["version"]) == (HUD, "Aither", "0.1.19"), "identity")
    fields = spec["settings"]
    check(set(fields) == {"overhead", "tooltip"} and
          all(v == {"type": "bool", "default": True} for v in fields.values()), "two toggles")
    key = "combat/hud/monsters"
    name = spec["resources"][key]
    style = read(project / name)
    check(style["overhead"] == "overhead" and style["tooltip"] == "tooltip", "settings bindings")
    report = infer(spec, {name: (project / name).read_bytes()})
    check(report["reasons"]["vk.combat.hud@1"] == [key] and not report["undeclared"], "contract")
    check([r["field"] for r in style["rows"]] == ["hp", "rage", "mp"] and
          [r["color"] for r in style["rows"]] == ["red", "blue", "yellow"], "meters")
    check(style["statusOrder"] == "source" and style["columns"] == 6 and style["statuses"], "icons")
    check(not list(project.glob("*.dll")), "native payload not allowed")
    print("PASS enemy HUD source and author settings")


def plans(a):
    from assemble import profile
    for i in range(4):
        folder = a.out / ("flags-" + str(i))
        flags = {"overhead": bool(i & 1), "tooltip": bool(i & 2)}
        profile(a.host, a.base, a.dist, folder, [HUD], {HUD: flags})
        lock = read(folder / "profile.lock")
        check(lock["settings"][HUD] == flags and lock["resources"]["combat/hud/monsters"] == HUD, "flags")
    for name, visibility in [("normal", HIDE), ("minimal", MENU)]:
        profile(a.host, a.base, a.dist, a.out / name, [HUD, PAUSE, visibility])
    print("PASS signed profiles: all four setting pairs; visibility and pause compositions")


def player(a):
    from pacing import displays, post, REPO
    profile = a.out / "normal"
    root = a.out / "battle"
    logs = root / "logs"
    private = root / "private"
    saved = private / "save/0.dat"
    root.mkdir()
    logs.mkdir()
    saved.parent.mkdir(parents=True)
    original = digest(a.slot)
    shutil.copyfile(a.slot, saved)
    check(digest(saved) == original, "private replay differs")
    cmd = [a.exe, "--hidden", "--data", a.data, "--logs", logs, "--save-root", private, "--load-slot", 0,
           "--test-game-seed", 1, "--route", REPO / "game/tests/routes/vk_story_fixtures/opening_inputs.txt",
           "--route-waypoints", ROOT.parent / "combat/m01-field.txt", "--test-route-camera-relative",
           "--test-combat-inputs", "--test-combat-seed", 1, "--test-combat-normal",
           "--test-combat-input-interval", 16, "--audio-backend", "null", "--test-seconds", 190,
           "--width", a.width, "--height", a.height, "--test-loaded-story", 10600, "--test-story-speed-10x"]
    cmd = list(map(str, cmd))
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("PAL4_", "VK_", "SDL_"))}
    env.update(__COMPAT_LAYER="HIGHDPIAWARE", PAL4_TEST_DISPLAY="1", PAL4_MOD_ROOT=str(profile),
               PAL4_TRACE_PRESENTATION="1", PAL4_MOD_LOG=str(root / "hits.jsonl"))
    receipt = dict(command=cmd, slot=original, lock=digest(profile / "profile.lock"), displays=displays())
    with (root / "stdout.log").open("wb") as out, (root / "stderr.log").open("wb") as err:
        game = subprocess.Popen(cmd, env=env, cwd=REPO, stdout=out, stderr=err)
        log = logs / "runtime.log"
        def trace():
            check(game.poll() is None, "player exited: " + str(game.returncode))
            text = log.read_text("utf8", errors="replace") if log.exists() else ""
            check(not any(x in text for x in ("fatal=", "combat HUD projection unavailable",
                                              "combat HUD unavailable", "first_runtime_failure=")), "runtime error")
            return text
        def wait(pattern, timeout=14):
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                text = trace()
                if re.search(pattern, text):
                    return text
                time.sleep(.05)
            raise TimeoutError(pattern)
        def tap(key, scan):
            post(game, key, scan, True)
            post(game, key, scan, False)
        def capture(name):
            file = logs / "frame.bmp"
            if file.exists():
                file.unlink()
            tap(0x7b, 0x58)
            deadline = time.monotonic() + 12
            while time.monotonic() < deadline:
                trace()
                time.sleep(.08)
                try:
                    b = file.read_bytes()
                except (FileNotFoundError, PermissionError):
                    continue
                if len(b) > 54 and b[:2] == b"BM" and len(b) == int.from_bytes(b[2:6], "little"):
                    (root / (name + ".bmp")).write_bytes(b)
                    return hashlib.sha256(b).hexdigest()
            raise TimeoutError(name)
        try:
            text = wait(r"combat HUD \d+x\d+ .*opponent\d+ bars=1", 140)
            display = next((s for s in text.splitlines() if s.startswith("test_display ")), "")
            check("desktop=3840x2160" in display and "saved_display_restore=skipped" in display, "wrong display")
            receipt["display"] = display
            tap(0x7a, 0x57)
            wait("presentation simulation hold")
            normal = capture("meters")
            tap(0x79, 0x44)
            wait(HIDE + "/screen hidden=63 paused=1")
            hidden = capture("hidden")
            tap(0x79, 0x44)
            wait(HIDE + "/screen hidden=0 paused=1")
            restored = capture("restored")
            check(normal != hidden and hidden != restored, "no visible transition")
            receipt.update(normal=normal, hidden=hidden, restored=restored)
            tap(0x7a, 0x57)
            text = wait(r"opponent\d+ bars=[01] icons=\d+ inspect=1 tooltip=1", 35)
            receipt["projections"] = [s for s in text.splitlines() if "combat HUD " in s][-12:]
            check(digest(a.slot) == original, "source slot changed")
            opened = [json.loads(s) for s in (root / "hits.jsonl").read_bytes().splitlines() if s.strip()]
            check({x.get("lock") for x in opened if x.get("event") == "open"} == {receipt["lock"]}, "wrong lock")
            receipt["status"] = "observed"
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(20)
            (root / "receipt.json").write_text(json.dumps(receipt, indent=2), encoding="utf8")
    print("PASS M01 real HUD, focus target, pause and layer transition; inspect captures for visual parity")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for option in ("host", "base", "dist", "out", "exe", "data", "slot"):
        p.add_argument("--" + option, type=lambda s: Path(s).resolve())
    p.add_argument("--width", type=int, default=1280)
    p.add_argument("--height", type=int, default=720)
    args = p.parse_args()
    source()
    if args.host or args.exe:
        check(args.out and not args.out.is_relative_to(ROOT.parents[2]), "external --out required")
    if args.host:
        check(args.base and args.dist and not args.out.exists(), "supply base, dist and fresh out")
        plans(args)
    if args.exe:
        check(args.slot and args.data, "supply original M01 10600 --slot and --data")
        player(args)
