"""Produce a verified, bounded texture edition from the original five private projects."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import shutil

import numpy as np
from PIL import Image
from editions import TEXTURE_BUDGET, editions, sha

BLOCK = 4 << 20


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read(path):
    return json.loads(path.read_text(encoding="utf8"))


def source_bytes(project, store, key):
    manifest = read(project / "mod.json")
    member = Path(manifest["resources"][key])
    index = read(project / member)
    if index["schema"] != 1 or index["chunkSize"] != BLOCK:
        raise ValueError("Unexpected source index")
    data = []
    for block in index["chunks"]:
        if len(block) != 64 or any(c not in "0123456789abcdef" for c in block):
            raise ValueError("Bad block key")
        payload = (store / block).read_bytes()
        if digest(payload) != block:
            raise ValueError("Source block hash mismatch")
        data.append(payload)
    raw = b"".join(data)
    if len(raw) != index["size"] or digest(raw) != member.stem:
        raise ValueError("Source content mismatch")
    return raw


def resize(raw):
    with Image.open(io.BytesIO(raw)) as image:
        if image.size != (4096, 4096):
            raise ValueError("Expected source 4096x4096")
        pixels = np.asarray(image.convert("RGBA"), dtype=np.uint8)

    def down(channel):
        plane = Image.fromarray(channel.astype(np.float32))
        return np.asarray(plane.resize((2048, 2048), Image.Resampling.LANCZOS), dtype=np.float32)

    # Filter premultiplied, linear-light colour to prevent halos. The PNG
    # must still be sRGB with straight alpha for the original material.
    alpha = pixels[:, :, 3].astype(np.float32) / 255.0
    filtered = np.clip(down(alpha), 0, 1)
    result = np.zeros((2048, 2048, 4), dtype=np.uint8)
    result[:, :, 3] = np.rint(filtered * 255).astype(np.uint8)
    for ch in range(3):
        c = pixels[:, :, ch].astype(np.float32) / 255.0
        linear = np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
        prem = np.clip(down(linear * alpha), 0, filtered)
        light = np.divide(prem, filtered, out=np.zeros_like(filtered), where=filtered > 1e-6)
        srgb = np.where(light <= .0031308, light * 12.92, 1.055 * np.power(light, 1 / 2.4) - .055)
        result[:, :, ch] = np.rint(np.clip(srgb, 0, 1) * 255).astype(np.uint8)
    out = io.BytesIO()
    Image.fromarray(result).save(out, format="PNG", compress_level=9)
    return out.getvalue()


def write(path, data):
    path.write_bytes((json.dumps(data, ensure_ascii=False, indent=2) + "\n").encode("utf8"))


def convert(source, out):
    source = source.resolve(strict=True)
    out = out.resolve()
    if out.exists() or out.is_relative_to(source) or out.is_relative_to(Path(__file__).resolve().parents[4]):
        raise ValueError("Use an independent new output outside the checkout")
    receipt = read(source / "receipt.json")
    if "textureRepair" in receipt:
        raise ValueError("Use the original inputs, not a previous conversion")
    upstream = read(Path(__file__).resolve().parents[1] / "sources.json")["entries"]
    # Validate every author archive and member before producing any output.
    projects = list(editions(source, upstream))
    store = out / "store"
    store.mkdir(parents=True)
    receipt["projects"] = {}
    changes = []
    for owner, root, _ in projects:
        target = out / "projects" / owner
        # Copy declared inputs only, never keys, caches or stale descriptors.
        target.mkdir(parents=True)

        manifest = read(root / "mod.json")
        for key, relative in list(manifest["resources"].items()):
            (target / relative).parent.mkdir(parents=True, exist_ok=True)
            if (owner, key) not in TEXTURE_BUDGET:
                shutil.copyfile(root / relative, target / relative)
            if not key.startswith("stream/"):
                continue
            if (owner, key) in TEXTURE_BUDGET:
                old, new = TEXTURE_BUDGET[owner, key]
                raw = source_bytes(root, source / "store", key)
                if digest(raw) != old:
                    raise ValueError("Original texture changed")
                encoded = resize(raw)
                if digest(encoded) != new:
                    raise ValueError("Different resampling result; check NumPy and Pillow versions")
                chunks = []
                for start in range(0, len(encoded), BLOCK):
                    block = encoded[start:start + BLOCK]
                    chunks.append(digest(block))
                    (store / chunks[-1]).write_bytes(block)
                member = "content/" + new + ".json"
                write(target / member, dict(schema=1, size=len(encoded), chunkSize=BLOCK, chunks=chunks))
                manifest["resources"][key] = member
                changes.append(dict(id=owner, key=key, sourceSha256=old, outputSha256=new))
            else:
                for block in read(root / relative)["chunks"]:
                    dest = store / block
                    if not dest.exists():
                        shutil.copyfile(source / "store" / block, dest)
        write(target / "mod.json", manifest)
        receipt["projects"][owner] = sha(target / "mod.json")
    receipt["textureRepair"] = dict(schema=1, algorithm="private-2k-linear-srgb-premultiplied-lanczos",
                                    textures=sorted(changes, key=lambda r: (r["id"], r["key"])))
    write(out / "receipt.json", receipt)
    verified = list(editions(out, upstream))
    print(len(verified), "editions verified;", len(changes), "textures resampled")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("source", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    convert(args.source, args.out)
