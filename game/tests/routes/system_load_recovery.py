"""Windows VK: reject a damaged private save, dismiss the warning and retry."""

import argparse
import ctypes
from ctypes import wintypes
from pathlib import Path
import shutil
import subprocess
import time


def press_enter(process):
    user = ctypes.WinDLL("user32", use_last_error=True)
    user.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user.IsWindowVisible.argtypes = [wintypes.HWND]
    user.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
    windows = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def visit(hwnd, _):
        pid = wintypes.DWORD()
        user.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        if pid.value == process.pid:
            name = ctypes.create_unicode_buffer(128)
            user.GetClassNameW(hwnd, name, len(name))
            if name.value == "SDL_app" and not user.IsWindowVisible(hwnd):
                windows.append(hwnd)
        return True

    user.EnumWindows(visit, 0)
    if len(windows) != 1 or process.poll() is not None:
        raise RuntimeError("expected one private hidden SDL window")
    for msg, flags in [(0x100, 0x001C0001), (0x101, 0xC01C0001)]:
        if not user.PostMessageW(windows[0], msg, 13, flags):
            raise ctypes.WinError(ctypes.get_last_error())
        time.sleep(.15)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ["exe", "data", "rmlui", "source", "run"]:
        parser.add_argument(name, type=Path)
    parser.add_argument("slot", type=int, choices=range(100), metavar="SLOT")
    parser.add_argument("story", type=int)
    parser.add_argument("--invalid-dat", type=Path, help="alternate damaged copy of the same slot")
    parser.add_argument("--expected-error", help="exact validation reason for --invalid-dat")
    args = parser.parse_args()
    if bool(args.invalid_dat) != bool(args.expected_error):
        parser.error("--invalid-dat and --expected-error must be supplied together")
    root = args.run.resolve()
    root.mkdir()
    (root / "logs").mkdir()
    (root / "save").mkdir()
    slot = str(args.slot)
    for ext in [".dat", ".png"]:
        name = slot + ext
        shutil.copyfile(args.source / "save" / name, root / "save" / name)
    save = root / "save" / (slot + ".dat")
    original = save.read_bytes()
    if args.invalid_dat:
        damaged = args.invalid_dat.read_bytes()
        if not damaged or damaged == original:
            raise ValueError("expected a different, nonempty damaged save")
        reason = args.expected_error
    else:
        cut = original.rindex(b"ARENA_SERIALIZE_FLAG") - 10
        if cut <= 0:
            raise ValueError("missing ArenaCache payload")
        damaged = original[:cut]
        reason = "ArenaCache prefix is invalid or truncated"
    log = root / "logs/runtime.log"
    exe = args.exe.resolve()
    command = [str(exe), "--hidden", "--test-seconds", "75", "--audio-backend", "null",
               "--data", str(args.data.resolve()), "--rmlui-data", str(args.rmlui.resolve()),
               "--save-root", str(root), "--logs", str(root / "logs"), "--width", "800",
               "--height", "600", "--load-slot", slot, "--test-loaded-story", str(args.story),
               "--test-system-load"]
    with (root / "output.log").open("wb") as out:
        process = subprocess.Popen(command, cwd=exe.parent, stdout=out, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 180

            def wait_log(message):
                while process.poll() is None and time.monotonic() < deadline:
                    if log.exists() and message.encode() in log.read_bytes():
                        return
                    time.sleep(.05)
                raise RuntimeError(f"missing {message}; player exit={process.poll()}; inspect {log}")

            wait_log(f"save loaded slot={slot} ")
            save.write_bytes(damaged)
            wait_log(f"System load rejected slot={slot} error={reason}")
            save.write_bytes(original)
            # Close the warning, select the same row, then confirm loading.
            for _ in range(3):
                time.sleep(1)
                press_enter(process)
            if process.wait(timeout=120) or f"System loaded slot={slot}\n" not in log.read_text(
                    encoding="utf-8", errors="replace"):
                raise RuntimeError(f"retry failed; inspect {log}")
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()


if __name__ == "__main__":
    main()
