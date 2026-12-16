"""Sample an already running private PAL4.exe fixture on Windows (Pillow, pywin32)."""

import argparse
import json
import re
import time
from datetime import datetime
from pathlib import Path

from PIL import Image

if __package__:
    from .effect_compare import TIMES, add_sampling_option
else:
    from effect_compare import TIMES, add_sampling_option


def event(line, pid):
    try:
        item = json.loads(line)
    except ValueError:
        return None
    if item.get("pid") != pid or item.get("event") != "override":
        return None
    cue = re.search(r"\\QA(\d{4})\.eft$", item.get("resource", ""), re.IGNORECASE)
    if not cue:
        return None
    return int(cue[1]), round(
        datetime.fromisoformat(item["time_utc"]).timestamp() * 1000
    )


def sample(start, capture, times=TIMES):
    images, timing = {}, {}
    for ms in times:
        delay = (start + ms) / 1000 - time.time()
        if delay > 0:
            time.sleep(delay)
        elapsed = round(time.time() * 1000) - start
        if abs(elapsed - ms) > 65:
            continue
        image = capture()
        if image is None:
            break
        images[ms] = image
        timing[str(ms)] = elapsed
    return images, timing


def save_sample(index, folder, images, timing, placement=None):
    if placement is not None:
        (folder / "origin.tsv").write_text(
            "\t".join(map(str, placement)) + "\n", encoding="ascii"
        )
    for ms, im in images.items():
        im.save(folder / f"{ms}.png", compress_level=1)
    (folder / "timing.json").write_text(json.dumps(timing), encoding="utf-8")
    print(index, folder.name, len(images), flush=True)


def run(args):
    if args.gate_dir is not None and not args.record_clock:
        raise ValueError("--gate-dir requires --record-clock")
    import ctypes.wintypes

    import win32gui as gui
    import win32process
    import win32ui

    ctypes.windll.user32.SetThreadDpiAwarenessContext(-4)
    windows = []

    def match(hwnd, _):
        if (
            win32process.GetWindowThreadProcessId(hwnd)[1] == args.pid
            and gui.GetWindowText(hwnd) == "PAL4-Application"
        ):
            windows.append(hwnd)

    gui.EnumWindows(match, None)
    (hwnd,) = windows
    names = json.loads(args.names.read_text(encoding="utf-8"))
    if not names or not all(
        re.fullmatch(r"[-.\w]+", n) and n not in (".", "..") for n in names
    ):
        raise ValueError("Invalid cue list")
    if args.record_clock:
        # Only scenes that query the system clock inside WobbleTask need
        # tighter polling. Check the private fixture before cue playback.
        scripts = args.names.parent / "content/gamedata/effect/script"
        wobble = set()
        for index in range(len(names)):
            asset = scripts / f"QA{index:04}.eft"
            if asset.is_file() and b"WobbleTask" in asset.read_bytes():
                wobble.add(index)
        placements = json.loads(args.names.with_name("origins.json").read_text(encoding="utf-8"))
        if set(placements) != set(names):
            raise ValueError("Fixture placements do not match cue list")
    args.out.mkdir(parents=True, exist_ok=False)
    dc = gui.GetDC(hwnd)
    src = win32ui.CreateDCFromHandle(dc)
    mem = src.CreateCompatibleDC()
    bmp = win32ui.CreateBitmap()
    bmp.CreateCompatibleBitmap(src, 800, 600)
    old = mem.SelectObject(bmp)

    def capture():
        if not gui.IsWindow(hwnd) or gui.IsIconic(hwnd):
            return None
        # GetClientRect may be virtualized at 150% scaling. Check the source DC.
        clip = ctypes.wintypes.RECT()
        ctypes.windll.gdi32.GetClipBox(dc, ctypes.byref(clip))
        if (clip.left, clip.top, clip.right, clip.bottom) != (0, 0, 800, 600):
            raise ValueError("Expected physical 800x600 client")
        mem.BitBlt((0, 0), (800, 600), src, (0, 0), 0x00CC0020)
        return Image.frombytes(
            "RGB", (800, 600), bmp.GetBitmapBits(True), "raw", "BGRX"
        )

    clock = None
    try:
        if args.record_clock:
            if __package__:
                from .effect_original_clock import OriginalClock
            else:
                from effect_original_clock import OriginalClock
            clock = OriginalClock(args.pid)
        with args.log.open("rb") as stream:
            stream.seek(0, 2)
            print("Ready: select New Game in the private fixture.", flush=True)
            if args.gate_dir is not None and (args.gate_dir / "equipment.json").exists():
                if __package__:
                    from .effect_hef_stage import sample as sample_hef
                else:
                    from effect_hef_stage import sample as sample_hef
                sample_hef(args, hwnd, clock, names, capture, save_sample)
                return
            if args.gate_dir is not None:
                if __package__:
                    from .effect_frame_gate import gated_cues
                else:
                    from effect_frame_gate import gated_cues
                for index, images, timing in gated_cues(
                        args, hwnd, clock, stream, event, names, capture, wobble):
                    name = names[index]
                    save_sample(index, args.out / name, images, timing, placements[name])
                return
            pending = b""
            last = time.monotonic()
            while gui.IsWindow(hwnd) and time.monotonic() - last < 90:
                line = stream.readline()
                if not line:
                    if clock:
                        state = clock.snapshot()
                        if state and state[2] < 1/60:
                            clock.history.append(state)
                    time.sleep(0.002 if clock else 0.005)
                    continue
                pending += line
                if not line.endswith(b"\n"):
                    continue
                cue = event(pending, args.pid)
                pending = b""
                if cue is None:
                    continue
                index, start = cue
                folder = args.out / names[index]
                folder.mkdir()
                if clock:
                    try:
                        images, timing = clock.record(
                            start, capture, args.times, folder, observe_wobble=index in wobble
                        )
                    except RuntimeError as error:
                        # An absent/short-lived clock invalidates this cue only.
                        # Never substitute wall time in a synchronized batch.
                        (folder / "failure.txt").write_text(str(error), encoding="utf-8")
                        print(index, folder.name, "unsampled:", error, flush=True)
                        last = time.monotonic()
                        if index == len(names) - 1:
                            return
                        continue
                else:
                    images, timing = sample(start, capture, args.times)
                save_sample(index, folder, images, timing, placements[names[index]] if clock else None)
                last = time.monotonic()
                if index == len(names) - 1:
                    return
            raise RuntimeError("Playback interrupted; check incomplete samples")
    finally:
        if clock:
            clock.close()
        mem.SelectObject(old)
        gui.DeleteObject(bmp.GetHandle())
        mem.DeleteDC()

        gui.ReleaseDC(hwnd, dc)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pid", type=int, required=True)
    for option in ("names", "log", "out"):
        parser.add_argument("--" + option, type=Path, required=True)
    parser.add_argument("--record-clock", action="store_true", help="Record private PAL4 1.1 RNG and GOM simulation time")
    parser.add_argument("--gate-dir", type=Path, help="Private comparison checkpoint directory")
    parser.add_argument("--gate-start", type=int, default=4000, help="Fresh startup request ID")
    add_sampling_option(parser)
    run(parser.parse_args())
