"""Verify four combat-policy projects against an assembled library, without executing guest code."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

BASE = "pal4.base"
SHARED = "daoanlan.rewards_shared"
ADDONS = ("daoanlan.engine_ym27o", "daoanlan.engine_foam26", "dbqw.murong_engine", SHARED)
LIBRARY = Path(__file__).resolve().parents[1]


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def read(path):
    return json.loads(path.read_bytes())


def write(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def digest(path):
    with path.open("rb") as src:
        return hashlib.file_digest(src, "sha256").hexdigest()


def run(host, *args, rejected=()):
    proc = subprocess.run([host, *args], capture_output=True, timeout=180)
    doc = json.loads(proc.stdout)
    if rejected:
        require(proc.returncode != 0 and not doc["ok"], f"unexpected acceptance: {args}")
        code = doc["error"]["code"]
        require(code in rejected, f"unrelated rejection: {doc['error']}")
        return code
    require(proc.returncode == 0 and doc["ok"], str(doc.get("error", "host failed")))
    return doc["data"]


def projects(root):
    policies = {}
    for key in ADDONS:
        spec = read(root / key / "mod.json")
        require(spec["id"] == key and spec["author"], f"bad source identity: {key}")
        require(spec["resources"] == {"rules/combat-policy/" + key: "content/policy.json"},
                f"unexpected resources: {key}")
        policies[key] = read(root / key / "content/policy.json")
    require(len(policies[SHARED]["parents"]) == 34, "changed shared gameplay support")
    require(sum(len(p["parents"]) for p in policies.values()) == 37, "changed gameplay matrix")
    return policies


def signed_policy(path):
    # Call only after CLI inspect has verified the archive, signature and all member bounds.
    raw = path.read_bytes()
    require(raw[:8] == b"P4MOD1\r\n", "unexpected package format")
    pos = 12
    for _ in range(struct.unpack_from("<I", raw, 8)[0]):
        n, size = struct.unpack_from("<II", raw, pos)
        pos += 8
        name = raw[pos:pos+n]
        pos += n
        if name == b"content/policy.json":
            return json.loads(raw[pos:pos+size])
        pos += size
    raise ValueError("missing signed policy")


def main(a):
    policies = projects(a.source)
    parents = sorted({parent for policy in policies.values() for parent in policy["parents"]})
    index = a.dist / "index.json"
    entries = read(index)["entries"]
    required = set(ADDONS) | set(parents)
    require(required <= entries.keys(), f"missing projects: {sorted(required - entries.keys())}")
    shared_api = SHARED + ".compatible"
    require(shared_api in entries[SHARED]["requires"]["interfaces"], "missing shared interface")
    supported = {key for key, entry in entries.items() if shared_api in entry.get("provides", {})}
    require(supported == set(policies[SHARED]["parents"]), "provider set differs from actual policy")
    a.out.mkdir(parents=True, exist_ok=False)
    records = []
    with tempfile.TemporaryDirectory(dir=a.out) as work:
        root = Path(work)
        lib = root / "library"
        lib.mkdir()
        trust = root / "trust.json"
        profile = root / "profile.json"
        keys = {key: entries[key]["key"] for key in required}
        keys[BASE] = read(a.base / "trust.json")[BASE]
        write(trust, keys)

        def link(key):
            name = key + ".p4mod"
            dest = lib / name
            src = a.base / "library" / name if key == BASE else a.dist / "packages" / name
            if key != BASE:
                require(digest(src) == entries[key]["digest"], f"changed package: {key}")
            try:
                os.link(src, dest)
            except OSError:
                shutil.copyfile(src, dest)
            return dest

        def plan(enabled, rejected=()):
            write(profile, {"base": BASE, "enabled": enabled})
            reply = run(a.host, "plan", lib, trust, profile, rejected=rejected)
            if rejected:
                records.append({"enabled": enabled, "rejected": reply})
                return None
            lock = reply["lock"]
            for key in enabled:
                require(lock["packages"][key]["digest"] == entries[key]["digest"], f"lost package: {key}")
                if key in ADDONS:
                    require(lock["resources"]["rules/combat-policy/" + key] == key, f"lost policy: {key}")
            branch = lock["saveBranch"]
            require(bool(branch), "missing gameplay save branch")
            records.append({"enabled": enabled, "branch": branch})
            return branch

        link(BASE)
        for key in ADDONS:
            archive = link(key)
            verified = run(a.host, "inspect", archive, trust)
            source = read(a.source / key / "mod.json")
            require(verified["origin"] == entries[key]["origin"], f"wrong attributed source: {key}")
            require(all(source[f] == verified[f] for f in ("id", "author", "version")), f"credit drift: {key}")
            require("vk.combat.policy@1" in verified["requires"]["capabilities"], f"missing capability: {key}")
            require(signed_policy(archive) == policies[key], f"changed policy: {key}")
        for key in ADDONS:
            plan([key], ("provider.missing",) if key == SHARED else ("dependency.missing",))
        for parent in parents:
            path = link(parent)
            addons = [k for k in ADDONS if parent in policies[k]["parents"]]
            branch = plan([parent])
            require(plan([parent, *addons]) == branch, "extension changed private save branch")
            if len(addons) > 1:
                for key in addons:
                    require(plan([parent, key]) == branch, "single extension changed private save branch")
            if SHARED not in addons:
                plan([parent, SHARED], ("provider.missing", "package.conflict"))
                plan([parent, *addons, SHARED], ("package.conflict", "provider.missing"))
            path.unlink()
            print(parent, *addons, flush=True)
    require(len(records) == 82, f"unexpected profile count: {len(records)}")
    write(a.out / "receipt.json", {"host": digest(a.host), "catalog": digest(index), "profiles": records})
    print("Verified", len(records), "profiles; no game or guest execution")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("host", "base", "dist", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--source", type=Path, default=LIBRARY)
    main(parser.parse_args())
