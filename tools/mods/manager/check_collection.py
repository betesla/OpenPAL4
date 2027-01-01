"""Exercise the signed host, using a NEW private manager directory, no player."""
import argparse
import json
from pathlib import Path
from manager import Manager
from offline_collection import load, select, require, package_id


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, type=Path)
    parser.add_argument("--base", required=True, type=Path, help="official signed <base-id>.p4mod")
    parser.add_argument("--base-key", required=True)
    parser.add_argument("--directory", required=True, type=Path)
    parser.add_argument("--key", required=True, help="independently approved port signer")
    parser.add_argument("--out", required=True, type=Path)
    batch = parser.add_mutually_exclusive_group(required=True)
    batch.add_argument("--all", action="store_true")
    batch.add_argument("--pick", action="append")
    parser.add_argument("--enable", action="append", default=[], help="comma-separated IDs for each successive selection")
    a = parser.parse_args()
    base = package_id(a.base.stem)
    rows = load(a.directory)
    selected = select(rows, rows if a.all else a.pick, {base})
    require(all(r["key"] == a.key for r in selected.values()), "independent signer mismatch")
    require(a.host.is_file() and a.base.is_file(), "host and base package required")
    a.out.mkdir(parents=True, exist_ok=False)
    store = Manager(a.out, a.host)
    store.trust_package("official", base, a.base_key)
    store.install_batch([{"author": "official", "id": base, "path": a.base}])

    def apply(ids):
        candidate = store.preview({"base": base, "enabled": sorted(ids)})
        receipt = store.activate(candidate)
        require(set(candidate["plan"]["lock"]["order"]) == set(ids) | {base}, "unexpected enabled graph")
        print(json.dumps({"selection": sorted(ids), **receipt}))
        return receipt["planned"]

    generation = apply([])
    receipt = store.install_collection(a.directory, selected, a.key)
    require(receipt["active"] == generation, "implicit activation")
    installed = store.status()["installed"]
    for name, entry in selected.items():
        require(installed[name]["sha256"] == entry["digest"] and installed[name]["origin"] == entry["origin"],
                "receipt mismatch: " + name)
    print(json.dumps(receipt))
    for choice in a.enable:
        apply(select(rows, choice.split(","), {base}).keys())
    apply([])


if __name__ == "__main__":
    main()
