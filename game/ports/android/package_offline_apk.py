"""Bundle an existing game installation into a signed Android offline APK."""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import tempfile
import sys
import zipfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools" / "portable"))
from package_sound import build_archive


ASSET_ROOT = "assets/pal4-offline/"
PAYLOAD = ASSET_ROOT + "payload/"
CPKS = {
    "2d.cpk", "database.cpk", "effect.cpk", "matfx.cpk", "palactor.cpk",
    "palobject.cpk", "palweapon.cpk", "scenedata.cpk", "script.cpk", "ui.cpk",
    "videoa.cpk", "videob.cpk",
}
DATA_DIRS = ("Common", "cursor", "Music", "PALWorld")
UI_ROOT = "mods/openpal4/gamedatas/ui/"
BUFFER_SIZE = 1024 * 1024


def checked_file(root, relative):
    path = PurePosixPath(relative)
    if (path.as_posix() != relative or path.is_absolute() or
            any(part in ("", ".", "..") for part in relative.split("/")) or
            any(ord(char) < 32 or char in "\\:" for char in relative)):
        raise ValueError(f"Invalid resource path: {relative!r}")
    source = root / path
    if not source.is_file() or not source.resolve().is_relative_to(root.resolve()):
        raise ValueError(f"Missing or out-of-tree resource: {source}")
    return source


def resources(gamedata, ui, sound_cpk):
    cpks = {file.name.lower(): file.name for file in gamedata.iterdir() if file.is_file()}
    if missing := CPKS - cpks.keys():
        raise ValueError(f"Missing CPKs: {', '.join(sorted(missing))}")
    for name in sorted(CPKS):
        relative = cpks[name]
        yield f"gamedata/{relative}", checked_file(gamedata, relative), None
    for name in DATA_DIRS:
        files = sorted(file for file in (gamedata / name).rglob("*") if file.is_file())
        if not files:
            raise ValueError(f"Game data directory is empty: {gamedata / name}")
        for file in files:
            relative = file.relative_to(gamedata).as_posix()
            yield f"gamedata/{relative}", checked_file(gamedata, relative), None

    # Sound is one raw CPK with leaf names, not 7101 installer entries.
    if not sound_cpk.is_file():
        raise ValueError(f"Missing generated sound CPK: {sound_cpk}")
    yield "gamedata/PALSound.cpk", sound_cpk, None

    deployment = checked_file(ui, "deployment.json")
    members = json.loads(deployment.read_text(encoding="utf-8"))["members"]
    for required in ("layouts/MainWindow.rml", "catalog.txt", "sprites.txt"):
        if required not in members:
            raise ValueError(f"UI deployment manifest is missing {required}")
    yield UI_ROOT + "deployment.json", deployment, None
    for relative, digest in sorted(members.items()):
        yield UI_ROOT + relative, checked_file(ui, relative), digest


def original_signature(name):
    if not name.startswith("META-INF/"):
        return False
    leaf = name.removeprefix("META-INF/")
    return "/" not in leaf and (
        leaf == "MANIFEST.MF" or leaf.endswith((".SF", ".RSA", ".DSA", ".EC"))
    )


def write_payload(apk, relative, path, expected_hash):
    entry = zipfile.ZipInfo(PAYLOAD + relative)
    entry.file_size = path.stat().st_size
    digest = hashlib.sha256()
    with path.open("rb") as source:
        sample = source.read(64 * 1024)
        if len(zlib.compress(sample, level=1)) < len(sample) * 0.95:
            entry.compress_type = zipfile.ZIP_DEFLATED
            entry._compresslevel = 1
        with apk.open(entry, "w") as target:
            size = 0
            block = sample
            while block:
                digest.update(block)
                target.write(block)
                size += len(block)
                block = source.read(BUFFER_SIZE)
    if size != entry.file_size or (expected_hash is not None and expected_hash != digest.hexdigest()):
        raise ValueError(f"Resource changed or failed deployment integrity check: {path}")
    return f"{size}\t{digest.hexdigest()}\t{relative}"


def bundle(base, output, inputs):
    # Python defaults to a 2 GiB ZIP64 threshold. APK signing needs classic ZIP
    # offsets, which can represent up to 4 GiB with 0xffffffff reserved.
    zipfile.ZIP64_LIMIT = 0xfffffffe
    with zipfile.ZipFile(base) as original, zipfile.ZipFile(output, "w", allowZip64=False) as apk:
        for entry in original.infolist():
            if entry.filename.startswith(ASSET_ROOT):
                raise ValueError("Use the installer APK before game data is appended")
            if entry.is_dir() or original_signature(entry.filename):
                continue
            with original.open(entry) as source, apk.open(entry, "w") as target:
                shutil.copyfileobj(source, target, BUFFER_SIZE)
        index = ["OPENPAL4-OFFLINE-1"]
        for relative, path, digest in inputs:
            index.append(write_payload(apk, relative, path, digest))
        apk.writestr(ASSET_ROOT + "index.tsv", "\n".join(index) + "\n", zipfile.ZIP_DEFLATED)
    return len(index) - 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("base", "gamedata", "ui", "build-tools", "keystore", "output", "cpk-tool"):
        parser.add_argument("--" + option, type=Path, required=True)
    args = parser.parse_args()
    if args.base.resolve() == args.output.resolve() or args.output.exists():
        parser.error("Output must be a new APK path")
    suffix = ".exe" if shutil.which("cmd.exe") else ""
    aapt = args.build_tools / ("aapt" + suffix)
    zipalign = args.build_tools / ("zipalign" + suffix)
    apksigner = args.build_tools / ("apksigner.bat" if suffix else "apksigner")
    badging = subprocess.check_output([aapt, "dump", "badging", args.base]).decode("utf-8", "replace")
    activities = [line for line in badging.splitlines() if line.startswith("launchable-activity:")]
    launchers = ("name='org.pal4.port.AndroidLauncherActivity'",
                 "name='org.pal4.port.OfflineInstallActivity'")
    if len(activities) != 1 or not any(name in activities[0] for name in launchers):
        parser.error("The base APK must include the OpenPAL4 launcher")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="pal4-offline-", dir=args.output.parent) as staging:
        staging_path = Path(staging)
        sound_cpk = staging_path / "PALSound.cpk"
        print("Packing and verifying PALSound.cpk", flush=True)
        sound_count = build_archive(args.gamedata / "PALSound", sound_cpk, args.cpk_tool)
        print(f"Verified {sound_count} original sound members", flush=True)
        inputs = list(resources(args.gamedata, args.ui, sound_cpk))
        if len({path.casefold() for path, _, _ in inputs}) != len(inputs):
            parser.error("Duplicate resource paths")
        unsigned = Path(staging) / "unsigned.apk"
        aligned = Path(staging) / "aligned.apk"
        signed = Path(staging) / "signed.apk"
        print(f"Bundling {len(inputs)} game and UI files", flush=True)
        count = bundle(args.base, unsigned, inputs)
        subprocess.run([zipalign, "-P", "16", "4", unsigned, aligned], check=True)
        subprocess.run([
            apksigner, "sign", "--ks", args.keystore, "--ks-key-alias", "androiddebugkey",
            "--ks-pass", "pass:android", "--key-pass", "pass:android", "--min-sdk-version", "26",
            "--v1-signing-enabled", "false", "--v2-signing-enabled", "true",
            "--v3-signing-enabled", "false", "--v4-signing-enabled", "false",
            "--out", signed, aligned,
        ], check=True)
        subprocess.run([apksigner, "verify", "--verbose", signed], check=True)
        subprocess.run([zipalign, "-c", "-P", "16", "4", signed], check=True)
        signed.rename(args.output)
    print(f"{args.output} ({args.output.stat().st_size} bytes, {count} resource files)")


if __name__ == "__main__":
    main()
