"""Compare a private Android APK or exported activation with the staged PC artifacts."""
import argparse
import hashlib
from pathlib import Path
import zipfile

from catalog import BASE, SHOWCASE, LABELS, TRIAL_FILES, check, digest, native, read


def apk_matches(apk, stage):
    expected = {"index.json", *TRIAL_FILES, *(f"packages/{name}.p4mod" for name in LABELS)}
    with zipfile.ZipFile(apk) as package:
        prefix = "assets/mods/"
        members = [p for p in package.infolist() if p.filename.startswith(prefix) and not p.is_dir()]
        actual = [p.filename[len(prefix):] for p in members]
        check(len(actual) == len(expected) and set(actual) == expected, "Missing, duplicate or unexpected APK assets")
        for entry, name in zip(members, actual):
            original = stage / name
            check(original.stat().st_size == entry.file_size, f"Length changed: {name}")
            h = hashlib.sha256()
            with package.open(entry) as f:
                for block in iter(lambda: f.read(1024 * 1024), b""):
                    h.update(block)
            check(h.hexdigest() == digest(original), f"Different APK bytes: {name}")
    print("APK byte equality:", len(expected), "members")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True, help="staged assets/mods directory")
    parser.add_argument("--proof", type=Path, required=True, help="PC report directory from catalog.py")
    parser.add_argument("--host", type=Path, required=True, help="prebuilt PC pal4_mod executable")
    parser.add_argument("--apk", type=Path)
    parser.add_argument("--session", type=Path, help="game process last-session.json from the same run")
    parser.add_argument("--profile", type=Path, help="optional exported profile.json for re-planning")
    parser.add_argument("--lock", type=Path, help="optional exported profile.lock for comparison")
    args = parser.parse_args()
    index = read(args.stage / "index.json")
    records = index["packages"]
    check(index["base"] == BASE and [r["id"] for r in records] == list(LABELS), "Catalog selection changed")
    # Legacy suite1 kept the showcase in its initial plan.
    legacy = not (args.proof / "showcase.lock").exists()
    expected = [BASE, *SHOWCASE] if legacy else [BASE]
    check([r["id"] for r in records if r["default"]] == expected, "Default activation changed")
    check(read(args.proof / "default.profile.json") == {"base": BASE, "enabled": expected[1:]},
          "Proof default profile differs from APK")
    if (args.proof / "official.json").exists():
        identity = read(args.proof / "official.json")
        check(not legacy and all(records[0][key] == value for key, value in identity.items()),
              "Staged official package differs from PC input")
        marker = args.proof / "isolated-signer.txt"
        if marker.exists():
            check(index.get("isolatedTestSigner") == marker.read_text(encoding="ascii") == identity["key"],
                  "Isolated test key mismatch")
        else:
            check("isolatedTestSigner" not in index, "Unexpected test signer")
        if args.apk:
            with zipfile.ZipFile(args.apk) as archive:
                abis = {item.split("/")[1] for item in archive.namelist()
                        if item.startswith("lib/") and item.endswith(".so")}
            check(abis == {"arm64-v8a"}, "Expected an ARM64-only P3 APK")
    trust = args.proof / "trust.json"
    check({r["id"]: r["key"] for r in records} == read(trust), "Catalog identity mismatch")
    for record in records:
        path = args.stage / "packages" / (record["id"] + ".p4mod")
        check(record["size"] == path.stat().st_size and record["sha256"] == digest(path),
              f"Catalog content mismatch: {record['id']}")
    if args.apk:
        apk_matches(args.apk, args.stage)
    profile = args.profile or args.proof / "default.profile.json"
    result = native(args.host, "plan", args.stage / "packages", trust, profile)
    if args.session:
        check(args.profile and args.lock, "Export both the launch profile and the lock alongside the session")
        event = read(args.session)
        check(event.get("status") in ("mounted", "disabled", "skipped"), "No successful runtime receipt")
        check(event.get("lockSha256") == result["lockSha256"], "Runtime selected a different PC lock")
        check(event.get("packages") == result["lock"]["packages"], "Runtime package identities changed")
        for path, owner in event["dffOwners"].items():
            check(owner == result["lock"]["resources"].get(path), f"Runtime model owner mismatch: {path}")
        print("Runtime matches PC:", event["status"], "observed DFFs:", len(event["dffOwners"]))
    if args.lock or not args.profile:
        expected = read(args.lock or args.proof / "default.lock")
        check(result["lock"] == expected, "The Android and PC locks differ")
    print("PC lock:", result["lockSha256"], "packages:", result["lock"]["order"])


if __name__ == "__main__":
    main()
