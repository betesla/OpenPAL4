"""Check material identity, CAS reuse, both signed volumes and optional VK host plans."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess

from convert import (LIB, META, PREFIX, VOLUMES, WIDTH, digest, encode, logical, parse, projects,
                     read, read_source, require, validate_image, verify_metadata)
from cryptography.exceptions import InvalidSignature


def negative_tests(root, registry):
    name = next(iter(VOLUMES))
    meta = {k: read(root / "proof" / name / k) for k in META}

    def reject(fn):
        try:
            fn()
        except (ValueError, InvalidSignature):
            return
        raise ValueError("unexpectedly accepted invalid input")

    for kind in META:
        changed = dict(meta)
        changed[kind] = bytes([meta[kind][0] ^ 1]) + meta[kind][1:]
        reject(lambda: verify_metadata(name, registry[name], changed))
    for suffix in ("101/../test.png", "../model.png", "101/body.dff", "101/x.png.exe",
                   r"101\x.png", "101/COM1.png", "101/.png", "101/nested/x.dds"):
        reject(lambda: logical("gamedata/PALActor/" + suffix))
    require(logical("gamedata/PALActor/101J25_J26/101_2.PNG") == PREFIX + "101j25_j26/101_2.png",
            "case folding lost original aliases")
    reject(lambda: validate_image("x.png", b"not a PNG"))
    reject(lambda: validate_image("x.dds", b"DDS "))


def offline(args, registry):
    root = args.converted
    require([name for name, *_ in projects(root, registry)] == list(VOLUMES), "wrong assembled projects")
    negative_tests(root, registry)
    report = parse(read(root / "receipt.json"))
    names, hashes, images, mapping = {}, {}, Counter(), []
    for name in VOLUMES:
        expected = report["packages"][name]["resources"]
        source = read_source(args.raw, args.feeds, name, registry[name])
        meta, files = next(source)
        for k, b in meta.items():
            require(read(root / "proof" / name / k) == b, "proof changed")
        require(files.keys() == expected.keys(), "texture membership")
        for key, data in source:
            sha = expected[key]["sha256"]
            require(key not in names and read(root / "store" / sha, WIDTH) == data, "lost or duplicate texture")
            names[key] = name
            hashes[sha] = len(data)
            kind, w, h, _ = expected[key]["image"]
            images[kind] += 1
            mapping.append(f'{key.removeprefix("stream/")}\t{sha}\t{len(data)}\t{w}\t{h}\n')
    require(set(hashes) == {p.name for p in (root / "store").iterdir()}, "unreferenced or missing blocks")
    require(len(names) == 255 and len(hashes) == 168 and sum(hashes.values()) == 206547238 and
            images == Counter(RGBA=100, RGB=32, DXT1=2, DXT5=121), "conversion counts or formats")
    if args.mapping:
        require(not args.mapping.resolve().is_relative_to(LIB.parents[2]), "private mapping required")
        with args.mapping.open("x", encoding="ascii", newline="\n") as out:
            out.writelines(sorted(mapping))
    print("PASS source P-256, ZIP files, 255 byte-exact paths, 100 actor folders, 168 shared blocks, invalid inputs")
    return names, hashes


def signed(args, registry, names, hashes):
    from assemble import profile, run
    root, host = args.out, args.host
    enabled = list(VOLUMES)
    plan = profile(host, args.base, args.dist, root, enabled)
    lock = plan["lock"]
    require(all(lock["resources"][k] == owner for k, owner in names.items()), "wrong owner in lock")
    require(not any(k.startswith("actors/palactor/") and v in VOLUMES
                    for k, v in lock["resources"].items()), "texture volume claimed the rig")
    expected = parse(read(root / "blocks.json", 16 << 20))
    require(all(expected[k] == size for k, size in hashes.items()), "wrong merged CAS plan")
    result = {}
    for name in enabled:
        package = root / "library" / (name + ".p4mod")
        manifest = run(host, "inspect", package, root / "trust.json")
        upstream = registry[name]
        origin = manifest["origin"]
        project = parse(read(args.converted / "projects" / name / "mod.json"))
        require(manifest["work"] == project["work"] and manifest["resources"] == project["resources"] and
                all(origin[k] == upstream[k] for k in ("sha256", "sourceKey", "author", "version")), "credit or resource drift")
        blocks = run(host, "stream-plan", package, root / "trust.json")
        own = parse(read(args.converted / "receipt.json"))["packages"][name]["resources"]
        require(blocks == {row["sha256"]: row["size"] for row in own.values()}, "wrong volume CAS plan")
        single = root / (name + ".json")
        single.write_bytes(encode({"base": "pal4.base", "enabled": [name]}))
        attempt = subprocess.run([str(host), "plan", str(root / "library"), str(root / "trust.json"), str(single)],
                                 capture_output=True, timeout=120)
        require(json.loads(attempt.stdout).get("error", {}).get("code") == "work.incomplete",
                "single-volume plan should require its counterpart")
        result[name] = {"original": upstream["sha256"], "vk": digest(read(package, 8 << 20)), "resources": len(own)}
    (root / "textures.json").write_bytes(encode({"work": result, "lockSha256": plan["lockSha256"]}))
    print("PASS VK inspection, combined host plan and application, single-volume rejection")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ("converted", "raw", "feeds"):
        ap.add_argument("--" + name, type=Path, required=True)
    ap.add_argument("--registry", type=Path, default=LIB / "sources.json")
    for name in ("mapping", "base", "host", "dist", "out"):
        ap.add_argument("--" + name, type=Path)
    args = ap.parse_args()
    registry = parse(read(args.registry))["entries"]
    names, hashes = offline(args, registry)
    extra = (args.base, args.host, args.dist, args.out)
    if any(extra):
        if not all(extra):
            ap.error("supply --base --host --dist --out together")
        signed(args, registry, names, hashes)


if __name__ == "__main__":
    main()
