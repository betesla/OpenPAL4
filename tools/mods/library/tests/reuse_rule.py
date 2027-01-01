"""Use an already pinned test rule on a new base without rotating the AVD's key.

The differential suite creates a disposable key for each execution. This
additional packaging step is for the two real players. Never change Android
trust or mix different rule implementations to get a passing comparison.
"""
import argparse
from pathlib import Path
import shutil
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from assemble import BASE, ROOT, check, read, run, save, sha
from stabilize import preserve


def checked(root, name, host):
    profile = read(root / "profile.json")
    lock = read(root / "profile.lock")
    key = read(root / "trust.json")[name]
    path = root / "library" / (name + ".p4mod")
    check(profile["base"] == BASE and name in [BASE, *profile["enabled"]], "inactive rule")
    spec = run(host, "inspect", path, root / "trust.json")
    check(spec["id"] == name and sha(path) == lock["packages"][name]["digest"], "unrelated source")
    return path, key


def rebind(a):
    check(not a.out.resolve().is_relative_to(ROOT), "use a private lab")
    cur, prev = (p / "replacement" for p in (a.candidate, a.prior))
    name, = read(cur / "profile.json")["enabled"]
    check(name.startswith("test.") and name.replace(".", "").isalnum(), "only laboratory rule pairs")
    base, base_key = checked(cur, BASE, a.host)
    _, previous_base_key = checked(prev, BASE, a.host)
    check(base_key == previous_base_key, "official signer changed")
    rule, old_key = checked(prev, name, a.host)
    new_rule, _ = checked(cur, name, a.host)
    check(preserve(rule, new_rule), "rule changed; an older signature cannot cover this version")
    a.out.mkdir(parents=True, exist_ok=False)
    for mode in ("stock", "replacement"):
        source = a.candidate / mode
        profile = read(source / "profile.json")
        check(profile == dict(base=BASE, enabled=[] if mode == "stock" else [name]), "wrong mode")
        target = a.out / mode
        library = target / "library"
        library.mkdir(parents=True)
        keys = {BASE: base_key}
        shutil.copyfile(base, library / base.name)
        if profile["enabled"]:
            keys[name] = old_key
            shutil.copyfile(rule, library / rule.name)
        save(target / "trust.json", keys)
        save(target / "profile.json", profile)
        lock = target / "profile.lock"
        plan = run(a.host, "apply", library, target / "trust.json", target / "profile.json", lock)
        check(plan["active"] and plan["lockSha256"] == sha(lock), "not active")
        check(bool(plan["lock"].get("saveBranch")) == bool(profile["enabled"]), "wrong isolation")
        check(plan["lock"]["packages"][BASE]["digest"] == sha(base), "wrong base")
        if profile["enabled"]:
            check(plan["lock"]["packages"][name]["digest"] == sha(rule), "wrong extension")
        print(mode, sha(lock))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("host", "prior", "candidate", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    rebind(parser.parse_args())
