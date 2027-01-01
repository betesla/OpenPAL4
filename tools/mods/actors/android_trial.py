"""Stage or audit the private Android swimsuit trial. No directory-wide copies."""
import argparse
import hashlib
import json
import struct
import zipfile
from io import BytesIO
from pathlib import Path

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey


def trial(package, trust, saves, previews=None):
    keys = json.loads(trust.read_bytes())
    key = bytes.fromhex(keys["demo.swim"])
    archive = package.read_bytes()
    if not archive.startswith(b"P4MOD1\r\n") or len(archive) > 64 << 20:
        raise ValueError("Expected a signed resource archive under the Android size limit")
    Ed25519PublicKey.from_public_bytes(key).verify(archive[-64:], archive[:-64])
    # Regenerate the allowlist instead of bundling unrelated trust entries.
    assets = {"demo.swim.p4mod": archive,
              "trust.json": (json.dumps({"demo.swim": key.hex()}, separators=(",", ":")) + "\n").encode()}
    # The local catalog is display data only. Android verifies the selected
    # archive independently, before every activation or version change.
    stream = BytesIO(archive)
    stream.seek(8)
    for _ in range(struct.unpack("<I", stream.read(4))[0]):
        name_size, size = struct.unpack("<II", stream.read(8))
        if stream.read(name_size) == b"mod.json":
            manifest = json.loads(stream.read(size))
            if manifest["id"] != "demo.swim":
                raise ValueError("Wrong package ID")
            assets["catalog.json"] = json.dumps(dict(version=manifest["version"], size=len(archive),
                sha256=hashlib.sha256(archive).hexdigest(), resources=len(manifest["resources"]))).encode()
            break
        stream.seek(size, 1)
    else:
        raise ValueError("No package manifest")
    if previews:
        for actor in ("106", "107"):
            image = (previews / f"{actor}-device.png").read_bytes()
            if not image.startswith(b"\x89PNG\r\n\x1a\n") or len(image) > 6 << 20:
                raise ValueError("Expected a PNG preview up to 6 MiB")
            assets[f"{actor}.png"] = image
    for slot in ("10.dat", "11.dat"):
        data = (saves / slot).read_bytes()
        if len(data) < 52 or struct.unpack_from("<I", data, 48)[0] != 10600:
            raise ValueError(f"{slot} is not an M01 trial save")
        assets[slot] = data
    if assets["10.dat"] == assets["11.dat"]:
        raise ValueError("The two outfits need different trial saves")
    return assets


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--previews", type=Path, help="optional 106-device.png / 107-device.png directory")
    for arg in ("package", "trust", "saves"):
        parser.add_argument("--" + arg, required=True, type=Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--stage", type=Path, help="new assets directory outside the repository")
    mode.add_argument("--apk", type=Path, help="verify all MOD assets in the assembled APK")
    args = parser.parse_args()
    assets = trial(args.package, args.trust, args.saves, args.previews)
    if args.stage:
        args.stage.mkdir(parents=True, exist_ok=False)
        folder = args.stage / "mods"
        folder.mkdir()
        for name, data in assets.items():
            (folder / name).write_bytes(data)
    else:
        with zipfile.ZipFile(args.apk) as apk:
            prefix = "assets/mods/"
            actual = [p[len(prefix):] for p in apk.namelist() if p.startswith(prefix)]
            if sorted(actual) != sorted(assets):
                raise ValueError("Unexpected or missing assets/mods members")
            for name, expected in assets.items():
                if apk.read(prefix + name) != expected:
                    raise ValueError("Different APK asset: " + name)
    print("demo.swim", hashlib.sha256(assets["demo.swim.p4mod"]).hexdigest())


if __name__ == "__main__":
    main()
