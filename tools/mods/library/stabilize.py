"""Keep released bytes on SDK-only changes. Operate on two private catalogs.

No signatures are replaced. Old and new packages must pass the same native
verifier. Compare every member except the two generated declaration files.
An implementation, manifest or asset change at the same version is an error.
"""
import argparse
import json
from contextlib import closing
from itertools import zip_longest
from pathlib import Path
import re
import shutil
import struct
import tempfile

from assemble import ROOT, check, read, run, save, sha, stage_block

HEADERS = frozenset(("sdk/pal4.d.ts", "sdk/pal4.h"))


def payload(path):
    # Only call on an archive that just passed native inspect. Preserve ALL
    # other bytes including the original, opaque signed manifest and sources.
    with path.open("rb") as f:
        check(f.read(8) == b"P4MOD1\r\n", "not a P4MOD1 archive")
        count, = struct.unpack("<I", f.read(4))
        for _ in range(count):
            n, size = struct.unpack("<II", f.read(8))
            name = f.read(n).decode("ascii")
            data = f.read(size)
            check(len(data) == size, "truncated archive")
            if name not in HEADERS:
                yield name, data
        check(len(f.read()) == 64, "missing or misplaced signature")


def preserve(before, after):
    with closing(payload(before)) as left, closing(payload(after)) as right:
        return all(x == y for x, y in zip_longest(left, right))


def version(s):
    check(re.fullmatch(r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}", s), "expected release semver")
    return tuple(map(int, s.split(".")))


def editions(before, candidate, replace):
    """A small SDK rebuild must never implicitly remove the other signed works."""
    old = before["entries"]
    updates = candidate["entries"]
    if not replace:
        check(old.keys() <= updates.keys(), "missing works")
        return updates, set()
    check(before["host"] == candidate["host"], "incremental rebuild requires the same frozen host")
    check(len(replace) == len(set(replace)) and set(replace) == updates.keys() <= old.keys(),
          "candidate must contain exactly the requested existing IDs")
    return {**old, **updates}, old.keys() - updates.keys()


def streams(path, manifest):
    """Read only signed descriptor references; never copy a superseded work's entire store."""
    needed = {member for key, member in manifest.get("resources", {}).items() if key.startswith("stream/")}
    if not needed:
        return set()
    blocks = set()
    for name, data in payload(path):
        if name in needed:
            needed.remove(name)
            names = json.loads(data)["chunks"]
            check(isinstance(names, list) and all(isinstance(b, str) and re.fullmatch("[0-9a-f]{64}", b)
                                                  for b in names), "invalid stream descriptor")
            blocks.update(names)
    check(not needed, "missing signed stream descriptor")
    return blocks


def main(a):
    check(not a.out.resolve().is_relative_to(ROOT) and not a.out.exists(), "new private folder required")
    before = read(a.before / "index.json")
    old = before["entries"]
    result = read(a.candidate / "index.json")
    check(sha(a.host) == result["host"], "different candidate host")
    replace = getattr(a, "replace", None)
    rows, carried = editions(before, result, replace)
    result["entries"] = rows
    blocks = {a.before: set(), a.candidate: set()}
    a.out.mkdir(parents=True)
    packages = a.out / "packages"
    packages.mkdir()
    kept, upgraded = [], []
    with tempfile.TemporaryDirectory() as temp:
        trust = Path(temp) / "trust.json"
        save(trust, {k: v["key"] for k, v in rows.items()})

        def verify(root, name, spec):
            path = root / "packages" / (name + ".p4mod")
            check(not path.is_symlink() and path.stat().st_size == spec["size"] and
                  sha(path) == spec["digest"], "index mismatch: " + name)
            manifest = run(a.host, "inspect", path, trust)
            check(manifest["id"] == name and manifest["origin"] == spec["origin"] and
                  manifest["version"] == spec["version"], "incorrect signed metadata: " + name)
            return path, manifest

        for name, row in rows.items():
            check(re.fullmatch(r"[a-z][a-z0-9._-]{0,95}", name) and ".." not in name, "invalid ID")
            source = a.before if name in carried else a.candidate
            path, manifest = verify(source, name, row)
            if name in old and name not in carried:
                prev = old[name]
                check(prev["key"] == row["key"], "different port signer: " + name)
                prior, prior_manifest = verify(a.before, name, prev)
                if prev["version"] == row["version"]:
                    if prev["digest"] != row["digest"]:
                        check(preserve(prior, path), "content changed without edition bump: " + name)
                        check(sha(prior) == prev["digest"] and sha(path) == row["digest"], "changed during audit")
                        kept.append(name)
                    rows[name] = prev
                    path, manifest, source = prior, prior_manifest, a.before
                else:
                    check(version(prev["version"]) < version(row["version"]), "downgrade: " + name)
                    upgraded.append(name)
            if replace:
                blocks[source].update(streams(path, manifest))
            dest = packages / path.name
            shutil.copyfile(path, dest)
            check(sha(dest) == rows[name]["digest"], "copy mismatch: " + name)
    # Manager verification rejects multiply linked objects, even identical ones.
    store = a.out / "store"
    store.mkdir()
    source = a.candidate / "store"
    if replace:
        for root, names in blocks.items():
            for block in sorted(names):
                stage_block(root / "store", store, block)
    elif source.is_dir():
        for block in source.iterdir():
            check(re.fullmatch("[0-9a-f]{64}", block.name) and not block.is_symlink() and
                  block.is_file() and sha(block) == block.name, "untrusted block")
            shutil.copyfile(block, store / block.name)
            check(sha(store / block.name) == block.name, "stored block changed")
    save(a.out / "provenance.json", dict(previous=sha(a.before / "index.json"),
         candidate=sha(a.candidate / "index.json"), preserved=kept, upgraded=upgraded,
         carried=sorted(carried)))
    save(a.out / "index.json", result)
    print("SDK-only, kept exact archives:", len(kept), "Revised:", upgraded, "Added:", sorted(rows.keys() - old.keys()))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("host", "before", "candidate", "out"):
        p.add_argument("--" + name, required=True, type=Path)
    p.add_argument("--replace", nargs="+", help="Exact subset built with assemble --only on this host")
    main(p.parse_args())
