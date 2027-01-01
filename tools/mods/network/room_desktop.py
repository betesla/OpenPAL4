"""Drive only the sealed hidden test process: no global input or clipboard."""
from ctypes import wintypes as w
import ctypes as c
import math
from pathlib import Path
import shutil
import subprocess
import sys

MODS = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(MODS / "dev"), str(MODS / "library/tests")]
from actor_replay import sealed, check, sha
from live import displays
import time
import json
import os
from pacing import post


def window(child):
    user = c.WinDLL("user32", use_last_error=True)
    callback = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    user.EnumWindows.argtypes = [callback, w.LPARAM]
    user.GetWindowThreadProcessId.argtypes = [w.HWND, c.POINTER(w.DWORD)]
    user.IsWindowVisible.argtypes = [w.HWND]
    user.GetClientRect.argtypes = [w.HWND, c.POINTER(w.RECT)]
    user.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
    user.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
    hits = []

    @callback
    def visit(handle, _):
        pid = w.DWORD()
        user.GetWindowThreadProcessId(handle, c.byref(pid))
        if pid.value == child.pid and not user.IsWindowVisible(handle):
            name = c.create_unicode_buffer(128)
            user.GetClassNameW(handle, name, len(name))
            if name.value.startswith("SDL_app"):
                hits.append(handle)
        return True

    user.EnumWindows(visit, 0)
    check(child.poll() is None and len(hits) == 1, "expected one private hidden SDL window")
    rect = w.RECT()
    check(user.GetClientRect(hits[0], c.byref(rect)) and rect.bottom > 0, "invalid window")

    def message(action, param, xy):
        pid = w.DWORD()
        user.GetWindowThreadProcessId(hits[0], c.byref(pid))
        check(child.poll() is None and pid.value == child.pid and not user.IsWindowVisible(hits[0]),
              "lost private window")
        check(user.PostMessageW(hits[0], action, param, xy), "input failed")

    return min(rect.right / 800, rect.bottom / 600), message


class Client:
    """Ordinary real-time player, not a paused editor. Each side owns its save branch."""
    def __init__(self, args):
        self.a = args
        self.folder = args.out / "desktop"
        self.folder.mkdir()
        self.profile = self.folder / "profile"
        shutil.copytree(args.fixture, self.profile)
        self.exe = args.seal / "windows/pal4-windows-vulkan.exe"
        manifest = json.loads((args.seal / "seal.json").read_bytes())
        sealed(args.seal, *[p for p in manifest["files"] if p.startswith("windows/")])
        self.process = None
        self.logs = self.folder / "logs"
        self.logs.mkdir()
        self.save = self.folder / "private/save/0.dat"
        self.save.parent.mkdir(parents=True)
        shutil.copyfile(args.slot, self.save)
        self.lock = sha(self.profile / "profile.lock")

    def start(self):
        env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("PAL4_", "SDL_", "VK_"))}
        env.update(PAL4_TEST_DISPLAY="1", PAL4_MOD_ROOT=str(self.profile),
                   PAL4_MOD_LOG=str(self.folder / "hits.jsonl"), __COMPAT_LAYER="HIGHDPIAWARE")
        command = [self.exe, "--hidden", "--data", self.a.data, "--logs", self.logs,
                   "--save-root", self.save.parent.parent, "--load-slot", "0", "--audio-backend", "null",
                   "--rmlui-data", self.a.ui, "--test-seconds", "300"]
        (self.folder / "launch.json").write_text(json.dumps(
            dict(command=list(map(str, command)), monitors=displays(), lock=self.lock)), encoding="utf8")
        with (self.folder / "stdout.log").open("xb") as out, (self.folder / "stderr.log").open("xb") as err:
            self.process = subprocess.Popen(command, cwd=MODS.parents[1], env=env, stdout=out, stderr=err)
        self.step()
        check("desktop=3840x2160" in self.trace() and "saved_display_restore=skipped" in self.trace(),
              "incorrect test display")
        time.sleep(1.8)
        self.shot("before")
        origin = self.state["render_player_position"]
        post(self.process, 0x57, 0x11, True)
        try:
            time.sleep(.45)
        finally:
            post(self.process, 0x57, 0x11, False)
        time.sleep(1.4)
        self.step()
        self.distance = math.dist(origin, self.state["render_player_position"])

    def step(self, frames=4):
        time.sleep(frames / 60.)
        deadline = time.monotonic() + 90
        while time.monotonic() < deadline:
            check(self.process.poll() is None, "desktop process exited")
            try:
                state = json.loads((self.logs / "status.json").read_bytes())
                if (state.get("application_state_id") == 1 and state.get("world") == "M01" and
                        str(state.get("scene")) == "1" and state.get("render_player_position")):
                    self.state = state
                    return
            except (ValueError, OSError):
                pass
            time.sleep(.3)
        raise RuntimeError("desktop not in M01")

    def click(self, x, y):
        scale, send = window(self.process)
        x += self.a.panel_left
        xy = (round(scale * y) << 16) | round(scale * x)
        send(0x200, 0, xy)
        send(0x201, 1, xy)
        self.step(9)
        send(0x202, 0, xy)
        self.step(9)

    def join(self, code):
        self.click(204, 103)
        _, send = window(self.process)
        for ch in code:
            send(0x102, ord(ch), 1)
        self.step(10)
        self.click(254, 154)

    def trace(self):
        return (self.logs / "runtime.log").read_text("utf8", errors="replace")

    def shot(self, label):
        self.step()
        (self.folder / (label + ".json")).write_text(json.dumps(self.state), encoding="utf8")

    def leave(self):
        self.click(160, 103)
        check(sha(self.save) == sha(self.a.slot), "desktop source slot changed")
        active = [v["lock"] for v in map(json.loads, (self.folder / "hits.jsonl").read_bytes().splitlines())
                  if v.get("event") == "open"]
        check(active and set(active) == {self.lock}, "another desktop profile activated")

    def close(self):
        if self.process and self.process.poll() is None:
            self.process.terminate()
            self.process.wait(15)
