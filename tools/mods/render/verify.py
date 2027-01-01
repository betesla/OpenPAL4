"""Cold, warm and device-recreated Q01 evidence on an isolated Windows VK player."""
import argparse
import ctypes
from ctypes import wintypes
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "combat"))
from live import displays


class Counters(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("faults", wintypes.DWORD)] + [
        (name, ctypes.c_size_t) for name in
        ("peak", "current", "poolPeak", "pool", "nonPagedPeak", "nonPaged", "page", "pagePeak")]


def run(args, name, phase):
    monitors = displays()
    root = args.output / name
    private = root / "private"
    private.mkdir(parents=True, exist_ok=True)
    logs = root / phase
    logs.mkdir()
    clean = {k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_", "VK_", "SDL_"))}
    clean.update(PAL4_TEST_DISPLAY="1", PAL4_MOD_Q01_REVIEW="1", PAL4_VK_GPU_TIMING="1",
                 PAL4_MOD_ROOT=str(args.sets / name.removesuffix("-low")), __COMPAT_LAYER="HIGHDPIAWARE")
    if name.endswith("-low"):
        clean["PAL4_VK_MOD_CAPS"] = "fragment"
    command = list(map(str, [args.exe, "--hidden", "--data", args.data, "--save-root", private,
                       "--logs", logs, "--width", 800, "--height", 600, "--scene-samples", 0,
                       "--audio-backend", "null"]))
    counters = Counters()
    counters.cb = ctypes.sizeof(counters)
    peak = 0
    with (logs/"process.log").open("wb") as log:
        with subprocess.Popen(command, env=clean, cwd=HERE.parents[2], stdout=log,
                              stderr=subprocess.STDOUT) as player:
            try:
                for _ in range(2400):
                    if ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(player._handle)),
                                                              ctypes.byref(counters), counters.cb):
                        peak = max(peak, counters.peak)
                    try:
                        status = player.wait(.1)
                    except subprocess.TimeoutExpired:
                        continue
                    if status:
                        raise RuntimeError(f"VK exited {status}; see {logs}")
                    break
                else:
                    raise TimeoutError(f"Q01: {logs}")
            finally:
                if player.poll() is None:
                    player.terminate()
    report = json.loads((logs/"review.json").read_bytes())
    trace = (logs/"runtime.log").read_text(encoding="utf-8", errors="replace")
    display = next(line for line in trace.splitlines() if line.startswith("test_display "))
    if not (peak and "desktop=3840x2160" in display and "saved_display_restore=skipped" in display
            and report["verified"] and report["coldCacheHit"] == (phase == "reopen")):
        raise RuntimeError(f"invalid evidence: {logs}")
    report.update(display=display, monitors=monitors, pid=player.pid, peakWorkingSetBytes=peak,
                  images={f.stem:hashlib.sha256(f.read_bytes()).hexdigest() for f in logs.glob("*.bmp")})
    if name in ("bloom", "halation"):
        post = report["post"]
        owner = "demo." + name
        if (post["order"] != ["highlights", "horizontal", "vertical", "composite"]
                or post["origins"][-1] != owner + "/render/pass/composite"
                or post["slots"] != 2 or post["barriers"] != 3 or not post["bytes"]
                or post["frames"] != 2 or post["error"] or not post["pixels"]
                or post["repeatPixels"] or post["restorePixels"]):
            raise RuntimeError(f"invalid GPU post graph, origin or rollback: {logs}")
    if name == "shaders":
        if (report["activation"]["pixels"] != report["pick"]["pixels"]
                or "demo.detail/" not in report["compilerDiagnostic"]
                or report["frames"]["composed"]["gpuMs"] is None):
            raise RuntimeError(f"wrong shader target, diagnostic or timestamp: {logs}")
    if name.startswith("rune"):
        low = name.endswith("-low")
        if ("shader/demo.rune/mark" not in report["order"]
                or ("shader/demo.rune/rim" in report["order"]) == low
                or report["cluePixels"] < 40 or (low and not report["disabled"])):
            raise RuntimeError(f"rune not readable or unexpected capability plan: {logs}")
    return report


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for key in ("exe", "data", "sets", "output"):
        p.add_argument("--"+key, type=Path, required=True)
    p.add_argument("--profiles", nargs="+", default=["classic", "shaders", "dusk", "rune", "rune-low"])
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    summary = {}
    for name in args.profiles:
        cold = run(args, name, "cold")
        reopened = run(args, name, "reopen")
        if cold["images"] != reopened["images"] or cold["key"] != reopened["key"]:
            raise RuntimeError("device recreation differs: "+name)
        summary[name] = {"cold":cold, "reopen":reopened}
        if "bloom" in summary and "halation" in summary:
            a, b = (summary[n]["cold"]["images"] for n in ("bloom", "halation"))
            if a["baseline"] != b["baseline"] or a["post"] == b["post"]:
                raise RuntimeError("replacement must change the composite, not the base")
        (args.output/"evidence.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
        print(name, cold["forward"], cold["coldMs"], cold["peakWorkingSetBytes"], flush=True)
