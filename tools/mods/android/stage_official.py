"""Build a fresh private launch catalog without key material, compilation or signing."""
import argparse
import json
import os
from pathlib import Path
import shutil
import tempfile

from catalog import (BASE, LABELS, SWIM_SHA, TRIAL, check, describe, digest, encode,
                     external, native, plans, read, trial_files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("source", "official", "host", "stage", "proof"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--fresh-test-signer", help="Exact 64-hex Ed25519 public key for an isolated new test installation only")
    args = parser.parse_args()
    source, official, stage, proof = map(external, (args.source, args.official, args.stage, args.proof))
    check(stage.name == "mods" and not stage.exists() and not proof.exists(), "Use fresh assets/mods and proof paths")
    check(not proof.is_relative_to(stage.parent) and not stage.is_relative_to(proof), "Keep reports outside APK")
    for folder in (source, official):
        check(not folder.is_relative_to(stage.parent) and not proof.is_relative_to(folder)
              and not stage.is_relative_to(folder), "Keep input folders separate")
    catalog = read(source / "index.json")
    entries = catalog["packages"]
    check(catalog["base"] == BASE and [e["id"] for e in entries] == list(LABELS), "Expected the complete old catalog")
    keys = {e["id"]: e["key"] for e in entries}
    signer = read(official / "trust.json")[BASE]
    if args.fresh_test_signer:
        check(not stage.parent.exists(), "An isolated test signer requires a brand new APK asset root")
        check(signer == args.fresh_test_signer and signer != keys[BASE], "Test public key differs or not a new signer")
    else:
        check(keys[BASE] == signer, "Official signer changed: refusing automatic key rotation")
    old = source / "packages" / (BASE + ".p4mod")
    new = official / "library" / old.name
    check(digest(old) == entries[0]["sha256"] and digest(new) != digest(old), "Expected old and updated base archives")
    check(new.stat().st_size <= 64 << 20, "Oversized base")
    expected = native(args.host, "inspect", new, official / "trust.json")
    methods = expected["provides"]["pal4.rules.damage"]["structured"]
    check({"elementStep", "skillDamage", "magicDamage", "extendedDamage"} <= methods.keys(),
          "Missing official TS damage methods")
    animation = expected["provides"]["pal4.rules.animation"]["structured"]
    check({"uvBind", "uvPlay"} <= animation.keys(), "Missing official animation methods")
    check(expected["id"] == BASE and expected["digest"] == digest(new), "Invalid official input")

    stage.parent.mkdir(parents=True, exist_ok=not args.fresh_test_signer)
    proof.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=stage.parent.parent) as work, tempfile.TemporaryDirectory(dir=proof.parent) as reports:
        root = Path(work) / "mods"
        temp = Path(reports) / "proof"
        temp.mkdir()
        library = root / "packages"
        library.mkdir(parents=True)
        trust = temp / "trust.json"
        previous_trust = temp / "prior-trust.json"
        previous_trust.write_bytes(encode(keys))
        keys[BASE] = signer
        trust.write_bytes(encode(keys))
        for entry in entries:
            name = entry["id"] + ".p4mod"
            package = new if entry["id"] == BASE else source / "packages" / name
            check(package.is_file() and not package.is_symlink() and package.stat().st_size <= 64 << 20, name)
            shutil.copyfile(package, library / name)
            check(digest(library / name) == (expected["digest"] if entry["id"] == BASE else entry["sha256"]),
                  "Archive differs from source: " + name)
        check(digest(library / (TRIAL + ".p4mod")) == SWIM_SHA, "Changed swim fixture")
        trial_files(source, root)
        index = describe(args.host, root, temp, keys)
        if args.fresh_test_signer:
            index["isolatedTestSigner"] = signer
            index["packages"][0]["author"] = "PC VK · 隔离测试签名"
            (root / "index.json").write_bytes(encode(index))
            (temp / "isolated-signer.txt").write_text(signer, encoding="ascii")
        identity = {k: index["packages"][0][k] for k in ("id", "version", "key", "sha256")}
        (temp / "official.json").write_bytes(encode(identity))
        # Preserve the previous verified revision for the device upgrade/rollback test only.
        prior = temp / "prior-base.p4mod"
        shutil.copyfile(old, prior)
        prior_info = native(args.host, "inspect", prior, previous_trust)
        check(prior_info["id"] == BASE and prior_info["digest"] == entries[0]["sha256"], "Invalid prior base")
        profile = temp / "official.profile.json"
        profile.write_bytes(encode({"base": BASE, "enabled": []}))
        reference = native(args.host, "plan", official / "library", official / "trust.json", profile)["lock"]
        check(set(reference["packages"]) == {BASE}, "Unexpected PC extensions")
        for filename in ("profile.lock", "lock.json"):
            if (official / filename).exists():
                check(reference == read(official / filename), "PC base-only lock differs: " + filename)
        classic = temp / "official.lock"
        classic.write_bytes(encode(reference))
        results = plans(args.host, library, temp, classic)
        os.rename(temp, proof)
        os.rename(root, stage)
    print(json.dumps(dict(official=identity, default=[], pc=results), ensure_ascii=True))


if __name__ == "__main__":
    main()
