"""Test a real mobile room client against a loopback host or a second sealed player. Dedicated AVD only."""
import argparse
import importlib.util
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import time
from unittest.mock import patch

MODS = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(MODS / "library"), str(MODS / "combat")]
from assemble import profile, read, save, sha, check
from live import displays


def prepare(a):
    name = "beifeng7p.parallel"
    host = a.seal / "windows/pal4_mod.exe"
    check(sha(host) == read(a.seal / "seal.json")["files"]["windows/pal4_mod.exe"]["sha256"], "CLI")
    options = {"address": "127.0.0.1", "lan": True} if a.relay else {"address": "", "lan": False}
    profile(host, a.base, a.dist, a.fixture, [name], {name: options})


def main(a):
    loader = importlib.util.spec_from_file_location("avd_lab", MODS / "ports/android_game/replay.py")
    lab = importlib.util.module_from_spec(loader)
    loader.loader.exec_module(lab)
    if a.relay:
        from room_gui_relay import run
        return run(a, lab)
    package = lab.PACKAGE
    name = "beifeng7p.parallel"
    lock = read(a.fixture / "profile.lock")
    check(lock["settings"][name]["lan"] is False and not lock["settings"][name]["address"], "loopback only")
    edition = name + "/" + lock["packages"][name]["version"] + "/4"
    check(a.out.resolve().is_relative_to(MODS.parents[1]) is False, "use a private output")
    a.out.mkdir(parents=True, exist_ok=False)
    adb = lab.adb
    marker = "network/room submitted=1"
    player = package + "/org.pal4.port.VulkanActivity"

    def status():
        return json.loads(lab.remote_private("files/vulkan-logs/status.json"))

    def require_front():
        foreground = adb("shell", "dumpsys", "window")
        check(any("mCurrentFocus=" in line and player in line for line in foreground.splitlines()),
              "private player lost focus")

    def shot(label):
        require_front()
        data = adb("exec-out", "screencap", "-p", binary=True)
        w, h = struct.unpack(">II", data[16:24])
        check(w > h and w <= 4096 and h >= 480, "landscape required")
        (a.out / (label + ".png")).write_bytes(data)
        return min(w / 800, h / 600)

    def exercise():
        deadline = time.monotonic() + 110
        while time.monotonic() < deadline:
            try:
                session = json.loads(lab.remote_private("files/mods/last-session.json"))
                current = status()
                if (session["lockSha256"] == sha(a.fixture / "profile.lock") and
                    session["status"] == "mounted" and current["application_state_id"] == 1 and
                    current["world"] == "M01" and str(current["scene"]) == "1"):
                    break
            except (RuntimeError, ValueError, KeyError, TypeError):
                pass
            time.sleep(.5)
        else:
            raise RuntimeError("no active signed room in M01")
        time.sleep(3)
        scale = shot("before")

        def tap(x, y):
            require_front()
            adb("shell", "input", "tap", round(scale*(a.panel_left+x)), round(scale*y))
            time.sleep(.9)

        mode = "--private-pair"
        if desktop:
            desktop.start()
            mode = "--private-relay"
        endpoint = "tcp:47461"
        with subprocess.Popen([a.peer, mode, edition], text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE) as host:
            connected = False
            try:
                code = host.stdout.readline().strip()
                check(re.fullmatch("[A-Z0-9]{20}", code), "no private test host")
                # Forward only a fresh AVD port to the host's loopback listener.
                adb("reverse", "--no-rebind", endpoint, endpoint)
                connected = True
                tap(204, 103)
                require_front()
                # Do not copy this short-lived invitation to the system clipboard,
                # persist it in output files or include it in error messages.
                try:
                    adb("shell", "input", "text", code)
                except Exception:
                    raise RuntimeError("invite input failed") from None
                time.sleep(.8)
                tap(254, 154)
                if desktop:
                    desktop.join(code)
                end = time.monotonic() + 25
                while time.monotonic() < end:
                    log = lab.remote_private("files/vulkan-logs/runtime.log")
                    if desktop:
                        desktop.step(8)
                    if marker.encode() in log and (not desktop or marker in desktop.trace()):
                        break
                    time.sleep(.1 if desktop else .7)
                else:
                    raise RuntimeError("game did not render the remote guest")
                # Input dispatch succeeded in earlier players even while the IME
                # remained on top of the scene. Keep that as a separate failure.
                for _ in range(20):
                    ime = adb("shell", "dumpsys", "input_method")
                    if re.search(r"\bmInputShown=false\b", ime):
                        break
                    time.sleep(.15)
                else:
                    raise RuntimeError("room joined but keyboard not confirmed hidden")
                screenshot = shot("paired")
                check(screenshot == scale, "display changed")
                if desktop:
                    desktop.shot("paired")
                tap(160, 103)
                if desktop:
                    end = time.monotonic() + 12
                    while time.monotonic() < end:
                        desktop.step()
                        if "network/room submitted=0" in desktop.trace().split(marker)[-1]:
                            break
                    else:
                        raise RuntimeError("desktop failed to remove departed mobile peer")
                    desktop.shot("after")
                    desktop.leave()
                stdout, _ = host.communicate(timeout=12)
                proof = "PASS private relay disconnected" if desktop else "PASS private pair disconnected"
                check(host.returncode == 0 and proof in stdout, "peer did not verify departure")
                rows = [json.loads(line[5:]) for line in stdout.splitlines() if line.startswith("pose ")]
                check(len(rows) == (2 if desktop else 1) and all(p["scene"] == "M01_1" for p in rows),
                      "wrong peer scene")
                if desktop:
                    check(desktop.distance > 1 and abs(rows[0]["x"] - rows[1]["x"]) +
                          abs(rows[0]["z"] - rows[1]["z"]) > 1, "coincident peers")
                save(a.out / "pose.json", rows)
                shot("after")
            finally:
                if host.poll() is None:
                    host.terminate()
                if connected:
                    adb("reverse", "--remove", endpoint)

    def observe(*args, **kw):
        if args[:3] == ("shell", "am", "start"):
            save(a.out / "displays.json", displays())
        result = adb(*args, **kw)
        if args[:3] == ("shell", "am", "start"):
            check("Status: ok" in result, "activity launch failed")
            exercise()
        return result

    cmd = ["replay.py", "--seal", a.seal, "--serial", a.serial, "--avd", a.avd,
           "--adb", a.adb, "--instrument-apk", a.instrument_apk, "--output", a.out / "device",
           "--ui", a.ui, "--fixture", a.fixture, "--slot", a.slot, "--data", a.data, "--duration", "2"]
    desktop = None
    if a.dual:
        from room_desktop import Client
        desktop = Client(a)
    try:
        with patch.object(lab, "adb", observe), patch.object(sys, "argv", list(map(str, cmd))):
            lab.main()
    finally:
        if desktop:
            desktop.close()
    receipt = read(a.out / "device/receipt.json")
    check(receipt["lockSha256"] == sha(a.fixture / "profile.lock"), "unexpected lock")
    check(marker in (a.out / "device/runtime.log").read_text(encoding="utf8", errors="replace"), "no guest")
    save(a.out / "receipt.json", dict(peer=sha(a.peer), pair=True, loopback=True, publicNetwork=False,
                                      platform="Android and Windows games" if desktop else "Android game to Windows transport",
                                      desktop=bool(desktop), lock=receipt["lockSha256"]))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    subs = p.add_subparsers(dest="op", required=True)
    for op in ("prepare", "run"):
        sub = subs.add_parser(op)
        sub.add_argument("--relay", action="store_true", help="Opt into local dual-player GUI rendezvous, never a public relay")
        names = ["seal", "fixture"]
        if op == "prepare":
            names.extend(["base", "dist"])
        else:
            sub.add_argument("--dual", action="store_true", help="Two real players with an invisible relay")
            sub.add_argument("--panel-left", type=int, default=260, choices=(0, 260),
                             help="Use 0 only with the original left-anchored player")
            names.extend(["adb", "instrument-apk", "out", "slot", "data", "ui", "peer"])
            for field in ("serial", "avd"):
                sub.add_argument("--" + field, required=True)
        for field in names:
            sub.add_argument("--" + field, type=Path, required=True)
    args = p.parse_args()
    (prepare if args.op == "prepare" else main)(args)
