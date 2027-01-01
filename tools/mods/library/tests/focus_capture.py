"""Audit projects, preflight signed combinations, decode native fixtures and optionally press F8."""
import argparse
from pathlib import Path
import json
import os
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT.parent)]
SHOT = "aither.screenshot"
BACKGROUND = "aither.background_run"
WINDOW = "dbqw.no_minimize"
GUARD = "beifeng7p.audio_focus"
RATE = "shizi.combat_speed"


def check(ok, message):
    if not ok:
        raise ValueError(message)


def projects():
    from capability_hints import infer
    for name, version, author in [(SHOT, "0.1.2", "Aither"), (BACKGROUND, "0.1.2", "Aither"),
                                  (WINDOW, "1.0.2", "懷●尐┡蔢"), (GUARD, "1.0.0", "北风7P")]:
        folder = ROOT / name
        project = json.loads((folder / "mod.json").read_bytes())
        check((project["id"], project["version"], project["author"]) == (name, version, author), name)
        files = {f: (folder / f).read_bytes() for f in project["resources"].values()}
        doc = json.loads(files["content/policy.json"])
        caps = set(project["requires"]["capabilities"])
        check(caps.issubset(infer(project, files)["reasons"]), "missing capability hint")
        if name == SHOT:
            rule = doc["actions"][0]
            check(rule["key"] == "F8" and rule["quality"] == 95 and rule["touch"], "defaults")
            check(project["settings"][rule["codecSetting"]]["default"] == "png", "format")
        elif name == WINDOW:
            check({doc[k] for k in ("run", "keepAudio", "noMinimize")} == set(project["settings"]), "toggles")
            check(all(s["default"] is True for s in project["settings"].values()), "defaults")
            buttons = json.loads(files["content/panel.json"])["controls"]
            check({b["value"] for b in buttons} == {1, -1, 2, -2, 3, -3} and
                  all(b["action"] == doc["action"] for b in buttons), "live UI")
        elif name == BACKGROUND:
            check(all(doc[k] is True for k in ("windowedOnly", "run", "keepAudio", "noMinimize")), "window")
        else:
            check(doc["muteOnBlur"] is True, "mute")
    print("PASS four independent source projects and inferred capabilities")


def profiles(a):
    from assemble import profile
    def plan(path, names, settings=None):
        profile(a.host, a.base, a.dist, a.out / path, names, settings)
    plan("png", [SHOT, BACKGROUND, GUARD])
    plan("jpg", [SHOT, WINDOW, GUARD], {SHOT: {"format": "jpg"}, WINDOW: {"keep_audio": False}})
    plan("bmp", [SHOT], {SHOT: {"format": "bmp"}})
    plan("mixed", [SHOT, RATE], {SHOT: {"toggle_key": "Shift+F8"}})
    for folder, names, settings, message in [
            ("duplicate", [SHOT, RATE], None, "F8"),
            ("badCodec", [SHOT], {SHOT: {"format": "gif"}}, "expected png, jpg or bmp")]:
        try:
            plan(folder, names, settings)
        except ValueError as e:
            check("controls.invalid" in str(e) and message in str(e), str(e))
            check(not (a.out / folder / "profile.lock").exists(), "invalid lock")
        else:
            raise ValueError("rejection missing: " + folder)
    print("PASS signed policies, audio overlay, F8 collision, rebind and codec validation")


def decode(directory):
    from PIL import Image
    files = sorted((directory / "snapshoot").iterdir())
    check(len(files) == 7, "expected 6 captures and 1 fallback")
    expected = [(x * 13, y * 19, (x + y) * 7) for y in range(13) for x in range(19)]
    for suffix, kind, count in [(".png", "PNG", 2), (".jpg", "JPEG", 2), (".bmp", "BMP", 3)]:
        images = [p for p in files if p.suffix == suffix]
        check(len(images) == count and len({p.read_bytes() for p in images}) == 1, suffix)
        with Image.open(images[0]) as image:
            check(image.format == kind and image.size == (19, 13), "metadata")
            rgb = image.convert("RGB")
            actual = [rgb.getpixel((x, y)) for y in range(13) for x in range(19)]
            error = max(abs(a - b) for p, q in zip(actual, expected) for a, b in zip(p, q))
            check(error <= (12 if kind == "JPEG" else 0), (kind, error))
    print("PASS independent decoder: dimensions, colors, orientation and sequence")


def player(a):
    from pacing import displays, post, REPO, PAGE
    from PIL import Image
    root = a.out / "opening-f8"
    logs, private = root / "logs", root / "private"
    root.mkdir()
    logs.mkdir()
    private.mkdir()
    profile = a.out / "png"
    check((profile / "profile.lock").is_file(), "missing signed profile")
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("PAL4_", "VK_", "SDL_"))}
    env.update(PAL4_TEST_DISPLAY="1", PAL4_TRACE_PRESENTATION="1", PAL4_MOD_ROOT=str(profile),
               PAL4_MOD_LOG=str(root / "mods.jsonl"), __COMPAT_LAYER="HIGHDPIAWARE")
    args = [a.exe, "--hidden", "--start-new-game", "--skip-movies", "--test-game-seed", "1",
            "--test-seconds", "150", "--audio-backend", "null", "--width", "800", "--height", "600",
            "--data", a.data, "--logs", logs, "--save-root", private]
    (root / "monitors.json").write_text(json.dumps(displays()), encoding="utf8")
    with (root / "stdout.log").open("wb") as stdout, (root / "stderr.log").open("wb") as stderr:
        game = subprocess.Popen(args, cwd=REPO, env=env, stdout=stdout, stderr=stderr)
        try:
            log = logs / "runtime.log"
            begin = last = time.monotonic()
            presses = 0
            while time.monotonic() - begin < 110:
                time.sleep(.05)
                check(game.poll() is None, "player exited")
                text = log.read_text("utf8", errors="replace") if log.exists() else ""
                check("fatal=" not in text and "NewGame stopped:" not in text, "startup failed")
                now = time.monotonic()
                pages = PAGE.findall(text)
                if not pages and "test_display " in text and now - last > .9:
                    post(game, 0x0d, 0x1c, True)
                    post(game, 0x0d, 0x1c, False)
                    last = now
                if not pages or pages[-1][3] != "1":
                    continue
                line = next((s for s in text.splitlines() if s.startswith("test_display ")), "")
                check("desktop=3840x2160" in line and "saved_display_restore=skipped" in line, "wrong screen")
                done = text.count("presentation captured snapshoot/")
                if presses == done and presses < 2:
                    post(game, 0x77, 0x42, True)
                    post(game, 0x77, 0x42, False)
                    presses += 1
                    last = now
                elif done == 2:
                    break
                elif now - last > 15:
                    raise TimeoutError("F8")
            else:
                raise TimeoutError("opening dialogue")
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(20)
    images = list((private / "snapshoot").glob("*.png"))
    check(len(images) == 2, "F8 did not capture twice")
    for file in images:
        with Image.open(file) as picture:
            check(picture.format == "PNG" and picture.convert("L").getextrema()[1] > 0, "empty capture")
    print("PASS two F8 exports from actual dialogue (not proof of OS focus or audible output)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("host", "base", "dist", "out", "decode", "exe", "data"):
        parser.add_argument("--" + option, type=lambda text: Path(text).resolve())
    args = parser.parse_args()
    projects()
    if args.decode:
        decode(args.decode)
    if args.host or args.exe:
        check(args.out and not args.out.is_relative_to(ROOT.parents[2]), "use a private output")
    if args.host:
        check(args.base and args.dist and not args.out.exists(), "supply base, dist and fresh out")
        profiles(args)
    if args.exe:
        check(args.data, "supply game data")
        player(args)
