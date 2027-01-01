"""Re-plan existing signed P0/P2 probes against a staged official APK in a fresh directory."""
import argparse
import os
from pathlib import Path
import re
import shutil
import tempfile

from catalog import BASE, check, digest, encode, external, native, read


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("fixture", "stage", "host", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    output, stage, source = map(external, (args.output, args.stage, args.fixture))
    check(not output.exists() and not output.is_relative_to(source)
          and not output.is_relative_to(stage.parent), "Use a new external fixture path")
    official = read(stage / "index.json")["packages"][0]
    check(official["id"] == BASE and official["system"], "Missing official archive")
    p2 = "probe.decorate" in read(source / "active/profile.json")["enabled"]
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as directory:
        root = Path(directory) / "fixture"
        store = root / "store"
        store.mkdir(parents=True)
        for block in (source / "store").iterdir():
            if re.fullmatch("[0-9a-f]{64}", block.name):
                check(digest(block) == block.name, "Corrupt fixture block")
                shutil.copyfile(block, store / block.name)
        # The native detach test also needs a real signed clean profile.
        # Omitting it turns the intended chapter.restart into an I/O failure.
        for name in (["active", "ts-only", "clean"] if p2 else ["active"]):
            previous, current = source / name, root / name
            library = current / "library"
            library.mkdir(parents=True)
            for package in (previous / "library").glob("*.p4mod"):
                archive = stage / "packages" / package.name if package.stem == BASE else package
                shutil.copyfile(archive, library / archive.name)
            trust = read(previous / "trust.json")
            trust[BASE] = official["key"]
            (current / "trust.json").write_bytes(encode(trust))
            shutil.copyfile(previous / "profile.json", current / "profile.json")
            result = native(args.host, "plan", library, current / "trust.json", current / "profile.json")
            lock = result["lock"]
            old = read(previous / "lock.json")
            expected = old["packages"]
            expected[BASE] = {"version": official["version"], "digest": official["sha256"]}
            check(lock["packages"] == expected, "Probe package selection changed")
            for field in ("hooks", "replacements", "resources", "settings"):
                check(old.get(field) == lock.get(field), "Probe configuration changed: " + field)
            (current / "lock.json").write_bytes(encode(lock))
            print(name, result["lockSha256"])
        os.rename(root, output)


if __name__ == "__main__":
    main()
