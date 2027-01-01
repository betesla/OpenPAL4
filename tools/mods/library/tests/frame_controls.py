"""Static, signed-host and optional private PC player checks for capture control packs."""
import argparse
from pathlib import Path
import hashlib
import json
import os
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
HIDE = "aither.hide_ui"
MENU = "aither.battle_menu_beta"
PAUSE = "aither.frame_pause"
LINE = "shizi.four_party"


def read(p):
    return json.loads(p.read_bytes())


def check(value, why):
    if not value:
        raise ValueError(why)


def source():
    for name, key, version in [(HIDE, "F10", "0.2.5"), (MENU, "F10", "0.1.2"), (PAUSE, "F11", "0.1.2")]:
        folder = ROOT / name
        project = read(folder / "mod.json")
        check((project["id"], project["version"], project["author"]) == (name, version, "Aither"), name)
        check(project["settings"]["toggle_key"]["default"] == key, "default")
        check(project["requires"]["capabilities"] == ["vk.presentation.controls@1"], "contract")
        actions = read(folder / "content/controls.json")["actions"]
        check(all(a["key"] == key and a["setting"] == "toggle_key" and a["touch"] for a in actions), "actions")
        if name == PAUSE:
            check(actions[1]["flipShift"] and actions[1]["target"] == actions[0]["id"], "clock link")
        else:
            check((MENU if name == HIDE else HIDE) in project["conflicts"], "mutual exclusion")
            check(actions[0].get("keep", []) == (["commands","selection","menuPointer"] if name == MENU else []), "keep")
    print("PASS source: package identities, controls, retained layers and conflict")


def contracts(a):
    from assemble import profile
    def plan(folder, enabled, settings=None):
        return profile(a.host, a.base, a.dist, a.out / folder, enabled, settings)
    plan("screen", [HIDE, PAUSE])
    plan("selected", [MENU, PAUSE])
    plan("swapped", [PAUSE], {PAUSE: {"toggle_key": "Shift+F9"}})
    plan("fallback", [HIDE], {HIDE: {"toggle_key": "unsupported"}})
    plan("rebound", [LINE, MENU], {MENU: {"toggle_key": "Alt+F10"}})
    for target, enabled, error, text in [
            ("mutual", [HIDE, MENU], "package.conflict", ""),
            ("duplicate", [LINE, HIDE], "controls.invalid", "F10")]:
        try:
            plan(target, enabled)
        except ValueError as e:
            check(error in str(e) and text in str(e), e)
            check(not (a.out / target / "profile.lock").exists(), "invalid lock published")
        else:
            raise ValueError("expected rejection: " + target)
    print("PASS signed packages: clock and filters compose; mutual exclusion, rebind and conflict")


def player(a):
    from pacing import displays, post, REPO, PAGE
    root = a.out / "opening"
    logs = root / "logs"
    logs.mkdir(parents=True)
    saved = root / "private"
    saved.mkdir()
    env = {k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_", "VK_", "SDL_"))}
    env.update(PAL4_TEST_DISPLAY="1", PAL4_TRACE_PRESENTATION="1", PAL4_MOD_ROOT=str(a.out / "screen"),
               PAL4_MOD_LOG=str(root/"mods.jsonl"), __COMPAT_LAYER="HIGHDPIAWARE")
    cmd = [a.exe, "--hidden", "--start-new-game", "--skip-movies", "--test-game-seed", "1",
           "--test-seconds", "150", "--audio-backend", "null", "--width", "800", "--height", "600",
           "--data", a.data, "--logs", logs, "--save-root", saved]
    receipt = dict(command=list(map(str,cmd)), monitors=displays(),
                   lock=hashlib.sha256((a.out/"screen/profile.lock").read_bytes()).hexdigest())
    with (root/"stdout.log").open("wb") as stdout, (root/"stderr.log").open("wb") as stderr:
        game = subprocess.Popen(receipt["command"], cwd=REPO, env=env, stdout=stdout, stderr=stderr)
        log = logs / "runtime.log"
        snap = logs / "frame.bmp"
        def trace():
            check(game.poll() is None, f"player exited {game.returncode}")
            text = log.read_text("utf8", errors="replace") if log.exists() else ""
            check("fatal=" not in text and "NewGame stopped:" not in text, "startup failed")
            return text
        def tap(key, scan):
            post(game,key,scan,True)
            post(game,key,scan,False)
        def wait(message, count=1):
            until = time.monotonic() + 12
            while time.monotonic() < until:
                if trace().count(message)>=count:
                    return
                time.sleep(.04)
            raise TimeoutError(message)
        def capture(name):
            if snap.exists():
                snap.unlink()
            tap(0x7b, 0x58)
            until = time.monotonic() + 10
            while time.monotonic() < until:
                trace()
                if snap.is_file() and snap.stat().st_size>54:
                    time.sleep(.12)
                    try:
                        content=snap.read_bytes()
                    except PermissionError:
                        continue
                    if content[:2]==b"BM" and len(content)==int.from_bytes(content[2:6],"little"):
                        (root/(name+".bmp")).write_bytes(content)
                        return hashlib.sha256(content).hexdigest()
                time.sleep(.04)
            raise TimeoutError("F12: "+name)
        try:
            begin = last = time.monotonic()
            while time.monotonic()-begin < 95:
                text = trace()
                pages = PAGE.findall(text)
                if pages and pages[-1][3]=="1":
                    break
                now=time.monotonic()
                if not pages and "test_display " in text and now-last>.9:
                    tap(0x0d,0x1c)
                    last=now
                time.sleep(.05)
            else:
                raise TimeoutError("no completed opening dialogue")
            display=next((s for s in text.splitlines() if s.startswith("test_display ")),"")
            check("desktop=3840x2160" in display and "saved_display_restore=skipped" in display, "wrong test screen")
            receipt.update(display=display, page=pages[-1])
            tap(0x7a,0x57)
            wait("presentation simulation hold")
            before=capture("paused")
            tap(0x79,0x44)
            wait(HIDE+"/screen hidden=63 paused=1")
            hidden=capture("hidden")
            tap(0x79,0x44)
            wait(HIDE+"/screen hidden=0 paused=1")
            restored=capture("restored")
            check(before!=hidden and restored!=hidden, "hidden capture did not change")
            post(game,0x10,0x2a,True)
            tap(0x7a,0x57)
            post(game,0x10,0x2a,False)
            wait("presentation simulation single seconds=")
            wait("presentation simulation hold",2)
            time.sleep(.3)
            check(trace().count("presentation simulation single seconds=")==1, "unexpected repeat")
            tap(0x7a,0x57)
            wait(PAUSE+"/pause hidden=0 paused=0")
            receipt.update(paused=before, hidden=hidden, restored=restored, status="observed")
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(20)
            (root/"receipt.json").write_text(json.dumps(receipt, indent=2), encoding="utf8")
    print("PASS PC opening: F11, F10 hide/restore, Shift+F11; inspect three captures for visual parity")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ["host","base","dist","out","exe","data"]:
        p.add_argument("--"+key,type=lambda s:Path(s).resolve())
    args=p.parse_args()
    source()
    if args.host:
        check(args.base and args.dist and args.out and not args.out.exists() and
              not args.out.is_relative_to(ROOT.parents[2]), "fresh external --out, --base and --dist required")
        contracts(args)
    if args.exe:
        check(args.out and args.data and not args.out.is_relative_to(ROOT.parents[2]) and
              not (args.out/"opening").exists(), "use a private external --out with a fresh opening directory")
        player(args)
