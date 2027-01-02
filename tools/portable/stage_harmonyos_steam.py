"""Stage and verify authenticated Steam indexes for the HarmonyOS HAP rawfile.

Self-contained (Python standard library only). Writes cpks.txt, ui.tsv and
hd-ui.json into entry/src/main/resources/rawfile/steam/; the HD UI ZIP is
published independently and is never bundled in the HAP.
"""
import argparse
from contextlib import nullcontext
import hashlib
import json
from pathlib import Path
import re
import sys
import tempfile
import zipfile
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PIN = ROOT / "launcher/versions/hd-ui.json"
DEFAULT_RAWFILE = ROOT / "game/ports/harmonyos/ohos-app/entry/src/main/resources/rawfile/steam"
UI_PREFIX = "mods/openpal4/gamedatas/ui/"
IGNORED = frozenset(("thumbs.db", "desktop.ini", ".ds_store"))


def tree(directory, prefix):
    for f in sorted(directory.iterdir(), key=lambda p: p.name.casefold()):
        if f.is_symlink():
            raise ValueError(f"不支持链接：{f}")
        if f.is_dir():
            yield from tree(f, prefix + "/" + f.name)
        elif f.name.casefold() not in IGNORED:
            yield prefix + "/" + f.name, f


def build_index(ui_dir, output):
    rows = []
    with (zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) if output else nullcontext()) as archive:
        for full, path in sorted(tree(ui_dir, UI_PREFIX.rstrip("/"))):
            name = full.removeprefix(UI_PREFIX)
            data = path.read_bytes()
            if archive:
                info = zipfile.ZipInfo(name)
                info.compress_type = zipfile.ZIP_DEFLATED
                archive.writestr(info, data)
            rows.append(f"{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{zlib.crc32(data)}\t{name}\n")
    return "".join(rows).encode("utf-8")


def verify_index(index, pin):
    if hashlib.sha256(index).hexdigest() != pin["indexSha256"]:
        raise ValueError("高清界面清单与已发布版本不一致，请更新 hd-ui.json 后再生成")


def stage(prepared: Path | None, rawfile: Path, release_dir: Path | None = None):
    pin_bytes = PIN.read_bytes() if PIN.is_file() else (rawfile / "hd-ui.json").read_bytes()
    pin = json.loads(pin_bytes)
    version = pin["version"]
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Invalid HD UI version")
    rawfile.mkdir(parents=True, exist_ok=True)
    cpks = rawfile / "cpks.txt"
    if not cpks.is_file():
        raise FileNotFoundError(f"Missing original CPK allowlist: {cpks}")
    lines = cpks.read_text(encoding="utf-8").splitlines()
    if len(lines) != 85 or not all(re.fullmatch(r"[0-9a-f]{64}  gamedata/[^ ]+\.cpk", line) for line in lines):
        raise ValueError("Steam CPK 校验清单无效")
    (rawfile / "hd-ui.json").write_bytes(pin_bytes)
    if prepared is not None:
        index = build_index(prepared, None)
        verify_index(index, pin)
        (rawfile / "ui.tsv").write_bytes(index)
        if release_dir:
            if release_dir.resolve().is_relative_to(rawfile.resolve()):
                raise ValueError("Release ZIP must be outside HAP rawfile")
            release_dir.mkdir(parents=True, exist_ok=True)
            target = release_dir / f"OpenPAL4-HD-UI-{version}.zip"
            with tempfile.TemporaryDirectory(dir=release_dir) as work:
                temp = Path(work) / target.name
                build_index(prepared, temp)
                digest = hashlib.sha256(temp.read_bytes()).hexdigest()
                size = temp.stat().st_size
                if (size, digest) != (pin["size"], pin["sha256"]):
                    raise ValueError(f"HD UI ZIP pin mismatch: size={size} sha256={digest}")
                temp.replace(target)
    elif (rawfile / "ui.tsv").is_file():
        verify_index((rawfile / "ui.tsv").read_bytes(), pin)
    else:
        print("NOTE: ui.tsv absent; pass --prepared <HD UI dir> to generate it", file=sys.stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--prepared", type=Path,
                        help="Prepared HD UI directory (contains manifest.json, layouts/, ...)")
    parser.add_argument("--rawfile", type=Path, default=DEFAULT_RAWFILE)
    parser.add_argument("--release-dir", type=Path,
                        help="Optional directory to build the pinned OpenPAL4-HD-UI-<version>.zip")
    args = parser.parse_args()
    stage(args.prepared, args.rawfile, args.release_dir)
