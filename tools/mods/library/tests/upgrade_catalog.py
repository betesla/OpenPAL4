"""Check a private port catalog update and rollback (no game or player profile)."""
import argparse
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent), str(HERE.parents[1] / "manager")]
from assemble import BASE, ROOT, check, read, save, sha
from manager import Manager
from matrix import installation


def version(value):
    check(re.fullmatch(r"(?:0|[1-9]\d*)(?:\.(?:0|[1-9]\d*)){2}", value), "invalid version: " + value)
    return tuple(map(int, value.split(".")))


def revisions(before, after):
    """These checks are for private conversions from one fixed upstream snapshot."""
    check(before.keys() <= after.keys(), "removed works: " + str(sorted(before.keys() - after.keys())))
    changed = {}
    for name, old in before.items():
        new = after[name]
        check(old["key"] == new["key"], "port signer changed: " + name)
        check(old["origin"] == new["origin"], "upstream identity changed: " + name)
        if old["digest"] == new["digest"]:
            check(old["version"] == new["version"], "same bytes attributed to another version: " + name)
        else:
            check(version(old["version"]) < version(new["version"]), "version reused or downgraded: " + name)
            changed[name] = [old["version"], new["version"]]
    return changed


def main(args):
    before = read(args.before / "index.json")["entries"]
    after = read(args.after / "index.json")["entries"]
    changed = revisions(before, after)
    selected = installation(before, args.ids)
    check(set(selected) == set(installation(after, args.ids)), "dependency set changed")
    check(set(changed).intersection(selected), "no update selected")
    check(not args.out.resolve().is_relative_to(ROOT), "use a private manager outside this checkout")
    args.out.mkdir(parents=True, exist_ok=False)
    manager = Manager(args.out / "manager", args.host)
    state = manager.root / "state.json"
    profile = dict(base=BASE, enabled=selected)
    author = "local.port"
    manager.trust_package("local.game", BASE, read(args.base / "trust.json")[BASE])
    for name in selected:
        manager.trust_package(author, name, before[name]["key"])

    def install(dist, index, first=False):
        packages = []
        if first:
            packages.append(dict(id=BASE, author="local.game", path=args.base / "library" / (BASE + ".p4mod")))
        for name in selected:
            row = index[name]
            packages.append(dict(id=name, author=author, path=dist / "packages" / (name + ".p4mod"),
                                 store=dist / "store", version=row["version"], sha256=row["digest"]))
        manager.install_batch(packages, approved_authors=["local.game", author], validate_profile=profile)

    def active(index):
        generation = manager.root / "generations" / read(state)["active"]
        lock = read(generation / "lock.json")
        for name in selected:
            row = index[name]
            actual = lock["packages"][name]
            check(actual["digest"] == row["digest"] and actual["version"] == row["version"],
                  "wrong active revision: " + name)
            check(sha(generation / "library" / (name + ".p4mod")) == row["digest"], "archive drift: " + name)
        return lock

    install(args.before, before, first=True)
    manager.activate(manager.preview(profile))
    old = active(before)
    install(args.after, after)
    check(active(before) == old, "install replaced the active generation before activation")
    manager.activate(manager.preview(profile))
    new = active(after)
    check(new != old, "update did not change the active graph")
    manager.rollback()
    check(active(before) == old, "rollback did not restore the original graph")
    manager.rollback()
    check(active(after) == new, "second rollback did not restore the new graph")
    save(args.out / "receipt.json", dict(schema=1, before=sha(args.before / "index.json"),
                                        after=sha(args.after / "index.json"), revisions=changed,
                                        activated=selected, rollback=True, gameplayVerified=False))
    print("Verified revisions:", changed, "Installed and rolled back:", selected)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("before", "after", "base", "host", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    parser.add_argument("--ids", nargs="+", required=True)
    main(parser.parse_args())
