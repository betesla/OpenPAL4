"""Convert a local LM107 fitting-room ZIP into an unsigned demo.swim project."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import stat
import struct
import tempfile
import zipfile
import zlib


MODELS = {"106", "107", "106j15", "106j16_j17"}
LIMIT = 64 << 20
SDK_RESERVE = 1 << 20


def encode(value):
    return (json.dumps(value, ensure_ascii=False, sort_keys=True, indent=2) + "\n").encode()


def members(archive):
    entries = archive.infolist()
    if len(entries) > 1024 or sum(item.file_size for item in entries) > 384 << 20:
        raise ValueError("ZIP member count or total uncompressed size exceeded")
    seen, assets = set(), {}
    for item in entries:
        name = item.filename.lower()
        if (item.filename != item.orig_filename or not item.filename.isascii()
                or not re.fullmatch(r"[a-z0-9_-]+(?:/[a-z0-9_-]+)*(?:\.[a-z0-9]+|/)", name)
                or name in seen or item.flag_bits & 1 or item.file_size > 32 << 20
                or stat.S_IFMT(item.external_attr >> 16) not in (0, stat.S_IFREG, stat.S_IFDIR)):
            raise ValueError(f"Invalid, duplicate or oversized member: {item.orig_filename!r}")
        seen.add(name)
        if item.is_dir() or name == "mod.json":
            continue
        parts = name.split("/")
        if (len(parts) != 4 or parts[:2] != ["gamedata", "palactor"] or parts[2] not in MODELS
                or not name.endswith((".dff", ".png", ".anm")) or not item.file_size):
            raise ValueError(f"Unexpected or empty fitting-room asset: {name}")
        assets["actors/" + "/".join(parts[1:])] = item
    for model in MODELS:
        prefix = f"actors/palactor/{model}/"
        for suffix in (".dff", "_shadow.dff"):
            if prefix + model + suffix not in assets:
                raise ValueError(f"Missing {model}{suffix}")
        for suffix in (".anm", ".png"):
            if not any(key.startswith(prefix) and key.endswith(suffix) for key in assets):
                raise ValueError(f"Missing {model} {suffix} files")
    return assets


def convert(source, output, version):
    if not re.fullmatch(r"(?:0|[1-9][0-9]{0,8})(?:\.(?:0|[1-9][0-9]{0,8})){2}", version):
        raise ValueError("Expected a release version such as 1.0.0")
    if not source.is_file() or source.stat().st_size > 256 << 20:
        raise ValueError("Expected a local ZIP no larger than 256 MiB")
    report_path = output.with_name(output.name + ".report.json")
    if output.exists() or output.is_symlink() or report_path.exists() or report_path.is_symlink():
        raise FileExistsError("Use a fresh output directory and sidecar name")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temp, source.open("rb") as stream:
        project = Path(temp) / "project"
        (project / "content").mkdir(parents=True)
        resources, blobs, counts = {}, {}, Counter()
        total_raw = total_packed = 0
        source_hash = hashlib.file_digest(stream, "sha256").hexdigest()
        stream.seek(0)
        with zipfile.ZipFile(stream) as archive:
            for key, item in sorted(members(archive).items()):
                raw = archive.read(item)
                if len(raw) != item.file_size:
                    raise ValueError(f"Truncated asset: {key}")
                total_raw += len(raw)
                counts[key.split("/")[2]] += 1
                digest = hashlib.sha256(raw).hexdigest()
                path = f"content/{digest}.p4z"
                resources[key] = path
                if path in blobs:
                    continue
                packed = struct.pack("<4sI", b"P4Z1", len(raw)) + zlib.compress(raw, 9)
                total_packed += len(packed)
                if total_packed >= LIMIT:
                    raise ValueError("Packed content exceeds package limit")
                (project / path).write_bytes(packed)
                blobs[path] = dict(rawBytes=len(raw), packedBytes=len(packed))
        manifest = encode(dict(format=1, id="demo.swim", role="extension", version=version,
                               hostApi="^1.0.0", resources=resources))
        # Include P4MOD1 header, signature, member records, plus a budget for
        # the SDK and generated metadata added later by the signing tool.
        estimate = (12 + 64 + total_packed + len(manifest) + SDK_RESERVE
                    + sum(8 + len(name) for name in [*blobs, "mod.json"]))
        if estimate >= LIMIT:
            raise ValueError(f"Insufficient 64 MiB package budget: {estimate}")
        (project / "mod.json").write_bytes(manifest)
        summary = dict(version=version, source=source.name, sourceSha256=source_hash,
                       resources=len(resources), models=dict(counts), uniqueFiles=len(blobs),
                       rawBytes=total_raw, packedBytes=total_packed, estimatedBytesWithReserve=estimate)
        sidecar = Path(temp) / "report.json"
        sidecar.write_bytes(encode(dict(**summary, blobs=blobs)))
        project.rename(output)
        sidecar.rename(report_path)
        print(json.dumps(dict(**summary, output=str(output), report=str(report_path))))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--version", required=True)
    args = parser.parse_args()
    convert(args.source, args.output, args.version)
