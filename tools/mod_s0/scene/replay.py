"""Private, hidden Windows VK Q01 material-study baseline. Requires pywin32 + Pillow."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess

from PIL import Image, ImageChops
import win32api


def sha(path):
    with path.open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def displays():
    modes = {}
    for monitor, _, _ in win32api.EnumDisplayMonitors():
        name = win32api.GetMonitorInfo(monitor)["Device"]
        mode = win32api.EnumDisplaySettings(name, -1)
        modes[name] = [mode.PelsWidth, mode.PelsHeight]
    if [3840, 2160] not in modes.values():
        raise RuntimeError(f"no current 4K display: {modes}")
    return modes


def capture(args, root, index):
    run = root / f"run-{index}"
    run.mkdir()
    for name in ("user", "logs"):
        (run / name).mkdir()
    cmd = [root / "bin/pal4-windows-vulkan.exe", "--data", args.data,
           "--rmlui-data", args.ui, "--width", "1920", "--height", "1080",
           "--save-root", run / "user", "--logs", run / "logs", "--audio-backend", "null",
           "--hidden", "--material-study", root / "pack", "--material-capture"]
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("PAL4_", "VK_", "SDL_"))}
    env.update(PAL4_TEST_DISPLAY="1", __COMPAT_LAYER="HIGHDPIAWARE",
               VK_DRIVER_FILES=str(args.icd), VK_ICD_FILENAMES=str(args.icd),
               TEMP=str(args.temp), TMP=str(args.temp))
    record = dict(started=datetime.now(timezone.utc).isoformat(), argv=list(map(str, cmd)),
                  current_modes=displays())
    with (run / "console.txt").open("wb") as log:
        subprocess.run(cmd, env=env, cwd=run, stdout=log, stderr=subprocess.STDOUT,
                       check=True, timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)
    logs = run / "logs"
    record["display"] = next(line for line in (logs / "runtime.log").read_text(encoding="utf8").splitlines()
                             if line.startswith("test_display "))
    if "desktop=3840x2160" not in record["display"] or "saved_display_restore=skipped" not in record["display"]:
        raise RuntimeError(record["display"])
    record["materials"] = (logs / "materials.txt").read_text().splitlines()
    if len(record["materials"]) != 5 or record["materials"][0] != "original-1.bmp 1920x1080 pbr_batches=0":
        raise RuntimeError("unexpected material capture")
    record["rgb_sha256"] = {}
    for name in ("original", "restore"):
        frame = image(root, index, name)
        if frame.size != (1920, 1080) or frame.getcolors(256) is not None:
            raise RuntimeError("incorrect extent or nearly empty image")
        record["rgb_sha256"][name] = hashlib.sha256(frame.tobytes()).hexdigest()
    return record


def image(root, index, name="original"):
    with Image.open(root / f"run-{index}/logs/{name}-1.bmp") as frame:
        return frame.convert("RGB")


def compare(left, right):
    delta = ImageChops.difference(left, right)
    r, g, b = delta.split()
    peaks = ImageChops.lighter(ImageChops.lighter(r, g), b)
    return dict(changed_pixels=left.width * left.height - peaks.histogram()[0],
                max_channel_delta=peaks.getextrema()[1], bounds=peaks.getbbox())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("build", "data", "ui", "pack", "icd", "temp", "output"):
        parser.add_argument("--" + name, type=lambda p: Path(p).resolve(), required=True)
    args = parser.parse_args()
    if args.icd.name.lower() != "nv-vk64.json":
        raise ValueError("this hardware baseline expects the NVIDIA 64-bit Vulkan manifest")
    root = args.output
    root.mkdir(parents=True, exist_ok=False)
    args.temp.mkdir(parents=True, exist_ok=True)
    binary = root / "bin"
    binary.mkdir()
    for pattern in ("pal4-windows-vulkan.exe", "*.dll", "*.spv"):
        for path in args.build.glob(pattern):
            shutil.copy2(path, binary)
    pack = root / "pack"
    pack.mkdir()
    (pack / "baked").mkdir()
    for pattern in ("manifest.tsv", "*.rgba", "baked/*.rgba"):
        for path in args.pack.glob(pattern):
            shutil.copy2(path, pack / path.relative_to(args.pack))
    camera = (Path(__file__).resolve().parents[2] / "q01/material_views.txt").read_text().splitlines()[0]
    (pack / "views.txt").write_text(camera + "\n", encoding="ascii")
    inputs = [args.data / "PALWorld/q01.cpk", args.data / "scenedata.cpk", args.icd]
    inputs.extend(p for p in (*binary.iterdir(), *pack.iterdir(), *(pack / "baked").iterdir()) if p.is_file())
    result = dict(scene="Q01", camera=camera, source_build=str(args.build),
                  binary_mtime=datetime.fromtimestamp((binary / "pal4-windows-vulkan.exe").stat().st_mtime,
                                                      timezone.utc).isoformat(),
                  gpu=subprocess.check_output(["nvidia-smi", "--query-gpu=name,driver_version",
                                               "--format=csv,noheader"], text=True).strip(),
                  sha256={str(p): sha(p) for p in inputs})
    result["runs"] = [capture(args, root, i) for i in (1, 2)]
    original = image(root, 1)
    original.save(root / "q01.png")
    diffs = {"between_runs": compare(original, image(root, 2))}
    for i in (1, 2):
        diffs[f"restore_{i}"] = compare(image(root, i), image(root, i, "restore"))
    result["differences"] = diffs
    (root / "scene.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    print(json.dumps(diffs))
    if any(pair["changed_pixels"] for pair in diffs.values()):
        raise SystemExit("Q01 image mismatch")


if __name__ == "__main__":
    main()
