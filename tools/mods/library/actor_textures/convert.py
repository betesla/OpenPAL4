"""Offline signed PALActor texture conversion. Never extract or run an upstream program."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import stat
import struct
import sys
import zipfile
import zlib

LIB = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(LIB))
sys.path.insert(0, str(LIB.parent))
from upstream import verify
from streams import checked

VOLUMES = {"starshine0.actor_textures": 123, "starshine0.actor_textures.part2": 132}
PREFIX = "stream/actors/palactor/"
WIDTH = 8 << 20
META = ("mod.json", "mod.sig", "feed.json", "feed.sig")
PATTERN = re.compile(r"gamedata/palactor/([a-z0-9_-]{1,64})/([a-z0-9_-]{1,64})\.(png|dds)", re.ASCII)


def require(value, message):
    if not value:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def encode(doc):
    return (json.dumps(doc, ensure_ascii=False, indent=2) + "\n").encode("utf8")


def unique(pairs):
    obj = dict(pairs)
    require(len(pairs) == len(obj), "duplicate JSON key")
    return obj


def parse(data):
    return json.loads(data, object_pairs_hook=unique)


def read(path, limit=1 << 20):
    info = checked(path)
    require(0 < info.st_size <= limit, "invalid length: " + str(path))
    return path.read_bytes()


def logical(path):
    require(path.isascii(), "non-ASCII actor path")
    match = PATTERN.fullmatch(path.lower())
    require(match, "invalid actor path: " + path)
    actor, name, extension = match.groups()
    for part in (actor, name):
        require(not re.fullmatch(r"con|prn|aux|nul|com[1-9]|lpt[1-9]", part), "device name")
    return PREFIX + actor + "/" + name + "." + extension


def validate_image(key, data):
    """Check the exact source subset accepted by the native loaders, without transcoding."""
    if key.endswith(".dds"):
        require(len(data) >= 128 and data[:4] == b"DDS ", "bad DDS")
        header = struct.unpack_from("<32I", data)
        height, width = header[3:5]
        require(header[1] == 124 and header[19] == 32 and header[20] & 4 and
                0 < width <= 4096 and 0 < height <= 4096 and header[6] <= 1 and
                not (header[28] & 0x20FE00), "invalid DDS dimensions")
        kind = data[84:88]
        levels = max(1, header[7])
        require(kind in (b"DXT1", b"DXT3", b"DXT5") and levels <= max(width, height).bit_length(), "bad DDS encoding")
        size = 128
        for level in range(levels):
            w, h = max(1, width >> level), max(1, height >> level)
            size += ((w + 3) // 4) * ((h + 3) // 4) * (8 if kind == b"DXT1" else 16)
        require(size <= len(data), "truncated DDS mip chain")
        return [kind.decode(), width, height, levels]
    require(data[:8] == b"\x89PNG\r\n\x1a\n" and data[8:16] == b"\0\0\0\rIHDR", "bad PNG")
    width, height, depth, color, compression, method, interlace = struct.unpack_from(">IIBBBBB", data, 16)
    require(0 < width <= 4096 and 0 < height <= 4096 and depth == 8 and color in (2, 6)
            and not (compression or method or interlace), "unsupported PNG")
    pos = 8
    payload = bytearray()
    while pos + 12 <= len(data):
        n, typ = struct.unpack_from(">I4s", data, pos)
        end = pos + 8 + n
        require(end + 4 <= len(data) and zlib.crc32(data[pos + 4:end]) == struct.unpack_from(">I", data, end)[0],
                "invalid PNG chunk")
        if typ == b"IDAT":
            payload.extend(data[pos + 8:end])
        pos = end + 4
        if typ == b"IEND":
            require(n == 0 and pos == len(data), "trailing PNG data")
            break
    else:
        raise ValueError("missing PNG IEND")
    stride = width * (3 if color == 2 else 4) + 1
    stream = zlib.decompressobj()
    pixels = stream.decompress(payload, stride * height + 1)
    require(len(pixels) == stride * height and stream.eof and not stream.unused_data and
            max(pixels[::stride]) <= 4, "invalid PNG rows")
    return ["RGB" if color == 2 else "RGBA", width, height, 1]


def verify_metadata(name, entry, meta):
    require(not entry.get("unverified") and entry["version"] == "1.0.1", "unverified or unsupported release")
    key = entry["sourceKey"]
    require(digest(meta["feed.json"]) == entry["feedSha256"], "feed digest")
    verify(meta["feed.json"], meta["feed.sig"], key)
    verify(meta["mod.json"], meta["mod.sig"], key)
    feed, manifest = (parse(meta[k]) for k in ("feed.json", "mod.json"))
    for doc in (feed, manifest):
        require(doc["schema"] == 1 and doc["public_key"] == key and doc["id"] == name and
                all(doc[k] == entry[k] for k in ("version", "name", "author")), "identity: " + name)
    require(all(feed[k] == entry[k] for k in ("sha256", "size", "description")), "release mismatch")
    require(manifest["kind"] == "content" and manifest["default_enabled"] is False and
            not manifest["conflicts"] and "settings" not in manifest and not manifest.get("entry"),
            "unexpected upstream choice or executable")
    rows = manifest["files"]
    require(len(rows) == VOLUMES[name], "wrong volume size")
    files = {}
    for row in rows:
        require(set(row) == {"path", "size", "sha256"} and type(row["size"]) is int and
                0 < row["size"] <= WIDTH and re.fullmatch("[0-9a-f]{64}", row["sha256"]), "invalid item")
        path = logical(row["path"])
        require(path not in files, "duplicate actor path")
        files[path] = row
    require(len({path.rsplit("/", 1)[0] for path in files}) == 50, "wrong directory count")
    return files


def read_source(raw, feeds, name, entry):
    archive = raw / (name + ".zip")
    require(checked(archive).st_size == entry["size"], "ZIP length")
    with archive.open("rb") as handle:
        require(hashlib.file_digest(handle, "sha256").hexdigest() == entry["sha256"], "ZIP digest")
        handle.seek(0)
        with zipfile.ZipFile(handle) as bundle:
            members = bundle.infolist()
            require(len(members) == VOLUMES[name] + 2 and len({x.filename.lower() for x in members}) == len(members)
                    and sum(x.file_size for x in members) <= 192 << 20, "ZIP bounds or duplicate member")
            for item in members:
                require(not item.is_dir() and item.filename.isascii() and not item.flag_bits & 1 and
                        0 < item.file_size <= WIDTH and stat.S_IFMT(item.external_attr >> 16) in (0, stat.S_IFREG),
                        "invalid ZIP entry")
            meta = {k: bundle.read(k) if k.startswith("mod.") else read(feeds / (name + "." + k)) for k in META}
            files = verify_metadata(name, entry, meta)
            require(set(bundle.namelist()) == {"mod.json", "mod.sig", *(row["path"] for row in files.values())},
                    "ZIP membership")
            yield meta, files
            for path, row in files.items():
                data = bundle.read(row["path"])
                require(len(data) == row["size"] and digest(data) == row["sha256"], "altered member: " + path)
                yield path, data


def descriptor(row):
    return {"schema": 1, "size": row["size"], "chunkSize": WIDTH, "chunks": [row["sha256"]]}


def target(row):
    return "content/" + row["sha256"] + ".json"


def work_for(volumes):
    folders = [prefix for files in volumes.values() for prefix in {p.rsplit("/", 1)[0] + "/" for p in files}]
    require(len(set(folders)) == len(folders) == 100, "actor families split between volumes")
    return {"id": "starshine0.actor_textures.collection", "name": "仙剑四·角色贴图与换装合集",
            "members": list(VOLUMES), "families": sorted(folders)}


def project_for(name, entry, files, work):
    return {"format": 1, "role": "extension", "hostApi": "^1.0.0", "id": name, "work": work,
            **{k: entry[k] for k in ("name", "version", "description", "author", "homepage")},
            "requires": {"capabilities": ["vk.resource.overlay@1", "vk.wardrobe.texture@1"]},
            "resources": {key: target(row) for key, row in sorted(files.items())}}


def package_receipt(name, entry, files, work, images, manifest_digest):
    resources = {key: {**row, "member": target(row), "image": images[row["sha256"]]} for key, row in sorted(files.items())}
    return {"source": {"id": name, **{k: entry[k] for k in ("version", "author", "name", "sha256", "size",
                                                             "feed", "feedSha256", "sourceKey")}},
            "upstreamManifestSha256": manifest_digest,
            "projectSha256": digest(encode(project_for(name, entry, files, work))), "resources": resources}


def receipt(packages):
    all_rows = [item for pkg in packages.values() for item in pkg["resources"].values()]
    sizes = {item["sha256"]: item["size"] for item in all_rows}
    return {"schema": 1, "logical": len(all_rows), "bytes": sum(r["size"] for r in all_rows),
            "unique": len(sizes), "storedBytes": sum(sizes.values()), "packages": packages}


def convert(raw, feeds, output, entries):
    require(not output.exists() and not output.is_relative_to(LIB.parents[2]) and
            not output.is_relative_to(raw) and not output.is_relative_to(feeds), "use a fresh external directory")
    checked(output, directory=True, optional=True)
    store = output / "store"
    store.mkdir(parents=True)
    volumes, images, manifests = {}, {}, {}
    for name in VOLUMES:
        source = read_source(raw, feeds, name, entries[name])
        meta, files = next(source)
        volumes[name] = files
        manifests[name] = digest(meta["mod.json"])
        proof = output / "proof" / name
        proof.mkdir(parents=True)
        for key, data in meta.items():
            (proof / key).write_bytes(data)
        for key, data in source:
            sha = files[key]["sha256"]
            if sha not in images:
                images[sha] = validate_image(key, data)
                with (store / sha).open("xb") as handle:
                    handle.write(data)
            else:
                require(key.endswith(".dds") == images[sha][0].startswith("DXT"), "conflicting texture aliases")
    work = work_for(volumes)
    packages = {}
    for name, files in volumes.items():
        path = output / "projects" / name
        (path / "content").mkdir(parents=True)
        package = project_for(name, entries[name], files, work)
        (path / "mod.json").write_bytes(encode(package))
        for row in files.values():
            member = path / target(row)
            if not member.exists():
                member.write_bytes(encode(descriptor(row)))
        packages[name] = package_receipt(name, entries[name], files, work, images, manifests[name])
    report = receipt(packages)
    (output / "receipt.json").write_bytes(encode(report))
    return report


def projects(root, registered):
    """Before signing, reconstruct all allowed files from the original P-256 manifests."""
    root = root.absolute()
    checked(root, directory=True)
    volumes, manifests, packages, images = {}, {}, {}, {}
    for name in VOLUMES:
        proof = root / "proof" / name
        meta = {key: read(proof / key) for key in META}
        volumes[name] = verify_metadata(name, registered[name], meta)
        manifests[name] = digest(meta["mod.json"])
    work = work_for(volumes)
    for name, files in volumes.items():
        project = root / "projects" / name
        checked(project / "content", directory=True)
        require({f.name for f in project.iterdir()} == {"mod.json", "content"} and
                {f.name for f in (project / "content").iterdir()} == {Path(target(r)).name for r in files.values()},
                "unexpected project contents")
        require(read(project / "mod.json") == encode(project_for(name, registered[name], files, work)), "manifest drift")
        for key, row in files.items():
            require(read(project / target(row)) == encode(descriptor(row)), "descriptor drift: " + key)
            sha = row["sha256"]
            if sha in images:
                continue
            data = read(root / "store" / sha, WIDTH)
            require(len(data) == row["size"] and digest(data) == sha, "CAS digest: " + sha)
            images[sha] = validate_image(key, data)
        packages[name] = package_receipt(name, registered[name], files, work, images, manifests[name])
    require(read(root / "receipt.json") == encode(receipt(packages)), "texture receipts do not match signed data")
    for name in VOLUMES:
        yield name, root / "projects" / name, registered[name]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for key in ("raw", "feeds", "out"):
        ap.add_argument("--" + key, type=Path, required=True)
    ap.add_argument("--registry", type=Path, default=LIB / "sources.json")
    args = ap.parse_args()
    result = convert(args.raw.resolve(), args.feeds.resolve(), args.out.absolute(), parse(read(args.registry))["entries"])
    print(json.dumps({key: value for key, value in result.items() if key != "packages"}))


if __name__ == "__main__":
    main()
