"""Stage authenticated UI indexes, optionally including the pinned offline ZIP."""
import argparse
from contextlib import nullcontext
import hashlib
import json
from pathlib import Path
import re
import tempfile
import zipfile
import zlib

from pal4_data_package import ORIGINAL_CPK_SHA256, UI_PREFIX, tree, validate_prepared_hd_ui


PIN = Path(__file__).resolve().parents[2] / "launcher/versions/hd-ui.json"


def stage(prepared, assets, release_dir=None, *, bundle=False):
    pin = json.loads(PIN.read_bytes())
    version = pin["version"]
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Invalid HD UI version")
    ui = validate_prepared_hd_ui(prepared)
    assets.mkdir(parents=True, exist_ok=True)
    # Do not leave a stale embedded archive when switching to a remote build.
    (assets / "ui.zip").unlink(missing_ok=True)
    if release_dir or bundle:
        if release_dir and release_dir.resolve().is_relative_to(assets.resolve()):
            raise ValueError("Release ZIP must be outside the APK assets")
        if bundle and release_dir:
            raise ValueError("Choose --bundle or --release-dir")
        folder = assets if bundle else release_dir
        folder.mkdir(parents=True, exist_ok=True)
        target = folder / ("ui.zip" if bundle else f"OpenPAL4-HD-UI-{version}.zip")
        with tempfile.TemporaryDirectory(dir=folder) as work:
            temp = Path(work) / target.name
            index = build_index(ui, temp)
            with temp.open("rb") as stream:
                digest = hashlib.file_digest(stream, "sha256").hexdigest()
            size = temp.stat().st_size
            if (size, digest) != (pin["size"], pin["sha256"]):
                raise ValueError(f"HD UI ZIP pin mismatch: size={size} sha256={digest} indexSha256={hashlib.sha256(index).hexdigest()}")
            verify_index(index, pin)
            temp.replace(target)
    else:
        index = build_index(ui, None)
        verify_index(index, pin)
    (assets / "ui.tsv").write_bytes(index)
    (assets / "hd-ui.json").write_bytes(PIN.read_bytes())
    (assets / "cpks.txt").write_text("".join(f"{sha}  {name}\n" for name, sha in sorted(
        ORIGINAL_CPK_SHA256.items())), encoding="utf-8", newline="\n")


def verify_index(index, pin):
    if hashlib.sha256(index).hexdigest() != pin["indexSha256"]:
        raise ValueError("UI index differs from the pinned release; publish a new HD UI version first")


def build_index(ui, output):
    rows = []
    with (zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) if output else nullcontext()) as archive:
        for full, path in sorted(tree(ui, UI_PREFIX.rstrip("/"))):
            name = full.removeprefix(UI_PREFIX)
            data = path.read_bytes()
            if archive:
                info = zipfile.ZipInfo(name)
                # Unix and Windows ZipInfo defaults differ even for identical
                # bytes. The native installer pins the complete archive.
                info.create_system = 0
                info.compress_type = zipfile.ZIP_DEFLATED
                archive.writestr(info, data)
            rows.append(f"{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{zlib.crc32(data)}\t{name}\n")
    return "".join(rows).encode("utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prepared", type=Path)
    parser.add_argument("assets", type=Path)
    parser.add_argument("--release-dir", type=Path)
    parser.add_argument("--bundle", action="store_true")
    parser.add_argument("--game-root", type=Path, help="Generate PREPARED from a local copy of gamedata/ui.cpk")
    parser.add_argument("--exporter", type=Path, help="Path to pal4-rmlui-export for --game-root")
    args = parser.parse_args()
    if args.game_root:
        from pal4_data_package import prepare_hd_ui
        prepare_hd_ui(args.game_root, args.prepared, exporter=args.exporter,
                      progress=lambda label, *_: print(label, flush=True))
    elif args.exporter:
        parser.error("--exporter requires --game-root")
    stage(args.prepared, args.assets, args.release_dir, bundle=args.bundle)
