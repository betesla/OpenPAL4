"""Write a fresh SD test tree, never game resources. Optional real test saves go in slots 3..99."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import sys
import tempfile
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[5] / "tools/portable"))
import pal4_data_package as maker


def hub_inputs(bench, output):
    """Build an optional hub RomFS from a plan, never live player/log files."""
    plan = bench / "plan.txt"
    names, files = set(), set()
    for line in plan.read_text(encoding="ascii").splitlines():
        if not line.strip():
            continue
        op, name = line.split()
        if not re.fullmatch(r"[a-z0-9_-]{1,32}", name) or name in names | {"request", "status", "plan"}:
            raise ValueError("invalid or repeated job")
        names.add(name)
        if op == "import":
            files.update(f"cases/{name}/{p}" for p in ("test.PAL4DATA", "bad.bin", "switch/test.pal4save",
                                                       "switch/ignored/child.pal4data"))
        elif op in ("run", "base"):
            files.add(f"runs/{name}/options.txt")
        else:
            raise ValueError("unexpected job type")
    if not names:
        raise ValueError("empty QA plan")
    for path in (bench / "waypoints").glob("*.txt"):
        if not re.fullmatch(r"[a-z0-9_-]+", path.stem):
            raise ValueError("invalid waypoint filename")
        files.add(f"waypoints/{path.name}")
    output.mkdir(parents=True, exist_ok=False)
    with (output / "inputs.txt").open("x", encoding="ascii", newline="\n") as manifest:
        for name in [*sorted(files), "plan.txt"]:
            target = output / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(bench / name, target)
            manifest.write(f"{hashlib.sha256(target.read_bytes()).hexdigest()}  {name}\n")


def prepare(sd, extras):
    sd.mkdir(parents=True, exist_ok=False)
    (sd / "switch/ignored").mkdir(parents=True)
    (sd / "switch/ignored/child.pal4data").write_bytes(b"not scanned")
    with tempfile.TemporaryDirectory() as directory:
        game = Path(directory)
        data = game / "gamedata"
        for name in (*maker.DIRS, "PALSound"):
            (data / name).mkdir(parents=True)
            (data / name / "ok.bin").write_bytes(name.encode())
        (data / "Music/青鸾峰.mp3").write_bytes(b"x" * 270000)
        hashes = {}
        for relative in maker.ORIGINAL_CPK_SHA256:
            path = game / relative.replace("/palworld/", "/PALWorld/").replace("/combatworld/", "/CombatWorld/")
            path.parent.mkdir(parents=True, exist_ok=True)
            payload = relative.encode()
            path.write_bytes(payload)
            hashes[relative] = hashlib.sha256(payload).hexdigest()
        ui = game / "test-ui"
        for name in maker.UI_REQUIRED:
            path = ui / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"ui")
        save = game / "save"
        save.mkdir()
        (save / "001.DAT").write_bytes(b"old")
        (save / "1.PNG").write_bytes(b"old-image")
        pack = sd / "test.PAL4DATA"
        with patch.dict(maker.ORIGINAL_CPK_SHA256, hashes, clear=True):
            # Keep this synthetic legacy import case loose, including the UTF-8
            # music path. Production builds require the real audio catalog.
            files = maker.source_files(game, True, ui_dir=ui)
            maker._build_files(files, pack, maker.HEADER, maker.ZERO)
            maker.verify(pack)
        (save / "001.DAT").write_bytes(b"new")
        (save / "1.PNG").write_bytes(b"new-image")
        (save / "02.dat").write_bytes(b"second")
        for extra in extras:
            slot, path = extra.split("=", 1)
            if not 3 <= int(slot) <= 99:
                raise ValueError("use slots 3..99")
            with (save / f"{int(slot)}.dat").open("xb") as target:
                target.write(Path(path).read_bytes())
        slots = sd / "switch/test.pal4save"
        maker.build_saves(save, slots)
        maker.verify(slots)
        payload = slots.read_bytes()
        index = payload.index(b"new-image")
        (sd / "bad.bin").write_bytes(payload[:index] + b"X" + payload[index + 1:])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sd", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--save", action="append", default=[], metavar="N=PATH")
    mode.add_argument("--hub-inputs", type=Path, metavar="ROMFS_DIR",
                      help="read an existing QA root and prepare a private RomFS")
    args = parser.parse_args()
    if args.hub_inputs:
        hub_inputs(args.sd, args.hub_inputs)
    else:
        prepare(args.sd, args.save)
