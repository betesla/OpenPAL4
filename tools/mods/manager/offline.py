"""Install an approved offline APK catalog; never execute a native game or engine."""
import argparse
import json
from pathlib import Path

from manager import Manager, read


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--manager-root", type=Path, required=True)
    parser.add_argument("--catalog", type=Path, required=True, help="assets/mods folder with index.json and packages/")
    parser.add_argument("--trust", type=Path, required=True, help="independently approved JSON object: package id -> signer key")
    args = parser.parse_args()
    if args.trust.resolve().is_relative_to(args.catalog.resolve()):
        parser.error("Supply trusted keys separately from the offline catalog")
    manager = Manager(args.manager_root, args.host)
    result = manager.install_catalog(args.catalog, read(args.trust, None))
    active = manager.root / "generations" / result["planned"]
    print(json.dumps({"planned": result["planned"], "binding": result["binding"],
                      "installed": sorted(result["installed"]), "profile": read(active / "profile.json", None)}))


if __name__ == "__main__":
    main()
