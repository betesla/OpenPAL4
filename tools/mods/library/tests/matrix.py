"""Verify package identity, single installs, mixed settings and lock atomicity."""
import argparse
from pathlib import Path
import tempfile
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from assemble import BASE, check, profile, read, run, save, sha

def installation(entries, requested):
    """Resolve package and interface predecessors for a test profile.

    This just chooses candidates; the actual host still checks version constraints,
    conflicts, active providers and the resulting signed lock.
    """
    result=[]
    pending=set()
    def visit(name):
        if name==BASE or name in result:return
        check(name in entries,"missing project dependency: "+name)
        check(name not in pending,"dependency cycle: "+name)
        pending.add(name)
        needs=entries[name].get("requires",{})
        for parent in sorted(needs.get("packages",{})):visit(parent)
        for api in sorted(needs.get("interfaces",{})):
            providers=[n for n in entries if api in entries[n].get("provides",{}) and n not in pending]
            check(providers,"missing interface provider: "+api)
            visit(next((n for n in result if n in providers),sorted(providers)[0]))
        pending.remove(name)
        result.append(name)
        # A multi-volume work is a set, not a circular package dependency.
        # Verify its other volumes only after marking this one as included.
        work = entries[name].get("work")
        if work:
            for other in work["members"]:
                check(entries.get(other, {}).get("work", {}).get("members") == work["members"],
                      "missing or incoherent work: " + other)
                visit(other)
    for name in requested:visit(name)
    return result

def main(a):
    root = a.out.resolve()
    entries = read(a.dist / "index.json")["entries"]
    # Work declarations are in the signed manifests, not the publisher index.
    with tempfile.TemporaryDirectory(dir=root.parent) as temp:
        trust = Path(temp) / "trust.json"
        save(trust, {name: row["key"] for name, row in entries.items()})
        # Inspect one volume at a time: an installed collection can be larger
        # than the native limit for a single active profile.
        for owner, row in entries.items():
            file = a.dist / "packages" / (owner + ".p4mod")
            check(file.is_file() and not file.is_symlink() and sha(file) == row["digest"], "package changed")
            manifest = run(a.host, "inspect", file, trust)
            check(manifest["id"] == owner, "wrong volume")
            if manifest.get("work"):
                entries[owner]["work"] = manifest["work"]

    def make(name, enabled, settings=None):
        return profile(a.host, a.base, a.dist, root / name, enabled, settings)

    make("off", [])
    for name, entry in entries.items():
        source = entry["origin"]
        check(source["id"] == name and source["author"] and source["sourceKey"], "missing credits")
        check(source["sourceKey"] != entry["key"], "upstream and port identities should differ")
        enabled=installation(entries,[name])
        if len(enabled)>1:
            try:make("missing-"+name,[name])
            except ValueError as exc:
                check(any(code in str(exc) for code in ("provider.missing","dependency.missing","work.incomplete")),str(exc))
            else:raise AssertionError("add-on activated without a required dependency: "+name)
        make(name,enabled)

    if getattr(a, "individual_only", False):
        # A targeted rebuild is not the full conflict/rollback matrix. Never
        # synthesize a rollback proof for the release ledger.
        save(root / "receipt.json", dict(entries=len(entries), host=sha(a.host),
                                         catalog=sha(a.dist / "index.json"), individualOnly=True))
        return

    if "shizi.four_party" in entries:
        make("team",["shizi.combat_speed","shizi.four_party"])
        make("playback",["daoanlan.auto_story","daoanlan.super_speed"])
    make("pacing", ["aither.story_fast_forward", "daoanlan.dialogue_speed"])
    make("drops", ["starshine0.drop_rate_100", "shizi.combat_speed"],
         {"shizi.combat_speed": {"default_speed":"1.5x"}})
    make("mixed", ["dbqw.lxfx_hard_v34", "shizi.combat_speed", "aither.color_memory",
                   "daoanlan.m19_xuliang_fix", "daoanlan.dialogue_speed", "pal4plus.dialogue_volume"],
         {"shizi.combat_speed":{"default_speed":"2x"}, "pal4plus.dialogue_volume":{"volume":175}})

    # A failed apply must leave the last working lock intact on disk.
    good, other = "dbqw.mg_v27", "dbqw.mushen_v24"
    if "dbqw.save_slots" in entries:
        for owner in (good, other):
            make("routed-"+owner,[owner,"dbqw.save_slots"])
    make("conflict", [good])
    target = root / "conflict"
    lock = target / "profile.lock"
    before = sha(lock)
    lib = target / "library"
    extra = other + ".p4mod"
    (lib / extra).write_bytes((a.dist / "packages" / extra).read_bytes())
    trust = target / "trust.json"
    save(trust, {**read(trust), other:entries[other]["key"]})
    bad = target / "bad.json"
    save(bad, {"base":BASE,"enabled":[good,other]})
    try:
        run(a.host,"apply",lib,trust,bad,lock)
    except ValueError as exc:
        check("package.conflict" in str(exc),str(exc))
    else:
        raise AssertionError("overlapping gameplay accepted")
    check(before == sha(lock),"failed transaction damaged the active lock")
    run(a.host,"apply",lib,trust,target / "profile.json",lock)
    check(before == sha(lock),"reapplying the good profile changed the lock")
    save(root / "receipt.json", dict(entries=len(entries), host=sha(a.host),
                                      catalog=sha(a.dist / "index.json"), rollback=before))

if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for k in ("base","dist","out","host"):
        parser.add_argument("--"+k,type=Path,required=True)
    parser.add_argument("--individual-only", action="store_true",
                        help="targeted SDK builds only: resolve each work, not the release combinations")
    main(parser.parse_args())
