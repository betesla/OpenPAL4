"""Bind private conversion results back to the pinned author registry.

Nothing in this module runs the original plug-in or contacts an author server.
"""
import hashlib
import json
from pathlib import Path
import zlib

HERE = Path(__file__).resolve().parent


def require(ok, message):
    if not ok:
        raise ValueError(message)


def read(path):
    return json.loads(path.read_bytes())


def project(root, name):
    path = root / "projects" / name
    require(path.resolve() == root.resolve() / "projects" / name and path.is_dir(), "invalid conversion path")
    return path


def outfits(folder, registered):
    if not folder:
        return
    report = read(folder / "receipt.json")
    require(report["schema"] == 1 and report["packages"], "expected outfit receipts")
    for name, row in sorted(report["packages"].items()):
        origin = row["source"]
        entry = registered[name]
        require(not entry.get("unverified") and origin["id"] == name and
                all(origin[k] == entry[k] for k in ("name", "version", "author", "sha256", "feed", "sourceKey")),
                "outfit source changed: " + name)
        path = project(folder, name)
        manifest = read(path / "mod.json")
        require(manifest["originalActorShadow"] == {row["actor"]: {
            "body": row["originalBodySha256"], "shadow": row["originalShadowSha256"]}}, "outfit basis changed")
        require(row["resources"].keys() == manifest["resources"].keys(), "different outfit files")
        for key, digest in row["resources"].items():
            file = path / manifest["resources"][key]
            require(file.resolve().is_relative_to(path) and file.stat().st_size <= (40 << 20), "invalid outfit path")
            packed = file.read_bytes()
            size = int.from_bytes(packed[4:8], "little")
            require(packed[:4] == b"P4Z1" and 0 < size <= (32 << 20), "bad outfit header")
            reader = zlib.decompressobj()
            decoded = reader.decompress(packed[8:], size + 1)
            require(len(decoded) == size and reader.eof and not reader.unused_data and
                    hashlib.sha256(decoded).hexdigest() == digest, "converted outfit bytes changed: " + key)
        yield name, path, entry


def extra_editions(folder):
    if not folder:
        return {}
    base = read(HERE / "gameplays/sources.json")
    registered = {r["id"]: r for r in read(HERE / "gameplays/extra_sources.json")["entries"]
                  if r["kind"] in ("archive", "inherits")}
    registered.update({r["id"]: dict(r, public_key=base["publicKey"]) for r in base["entries"]})
    pending = {}
    for source in read(folder / "sources.json")["entries"]:
        name = source["id"]
        entry = registered[name]
        require(name not in pending and all(source[k] == v for k, v in entry.items()),
                "release changed or duplicated: " + name)
        assets = source["assetSource"]
        parent = registered[assets["id"]]
        require(all(assets[k] == parent[k] for k in ("id", "version", "author", "public_key", "manifestSha256")),
                "unverified parent edition: " + name)
        # Preserve both authors, including when a balance variant inherits
        # artwork and scene files from a different signed edition.
        meta = dict(entry, description=source["description"], sourceKey=entry["public_key"],
                    feed=entry["update_url"], assetSource=assets)
        pending[name] = (name, project(folder, name), meta)
    require(pending, "no converted editions")
    return pending
