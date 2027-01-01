"""Offline catalog reconstruction and optional real signed-plan/profile checks."""
import argparse
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHOP, RESET = "aither.pocket_shop", "aither.magic_reset"
REST = "aither.save_rest"
STAGES = (0, 10300, 11100, 20200, 20600, 21600, 22100, 30201, 31200, 40401,
          50100, 50600, 51400, 60200, 60800, 61003, 70700, 70800, 80800, 90100,
          90300, 100600, 110500, 130500, 130700, 131100, 140101, 141400, 150100, 161100)
BOSS = (0, 61100, 90800, 101100, 130500, 140100, 140700)


def read(path):
    return json.loads(path.read_bytes())


def check(ok, what):
    if not ok:
        raise ValueError(what)


def stamp(rows):
    return hashlib.sha256(json.dumps(sorted(rows), separators=(",", ":")).encode()).hexdigest()


def verify():
    for name, version, cap, key in [(SHOP, "0.1.29", "trade.catalog", "trade/catalog"),
                                    (RESET, "0.1.13", "skills.respec", "skills/respec")]:
        manifest = read(ROOT / name / "mod.json")
        check(manifest["id"] == name and manifest["version"] == version and
              manifest["author"] == "Aither" and key in manifest["resources"], name)
        check(set(manifest["requires"]["capabilities"]) ==
              {"vk." + cap + "@1", "vk.save.branch@1"}, "private writer")
        source = read(ROOT / "sources.json")["entries"][name]
        original = {"id": name, **{k: source[k] for k in ("version","author","sourceKey","sha256")}}
        check(manifest["origin"] == original, "upstream revision metadata")
    rest=read(ROOT / REST / "mod.json")
    original_rest=read(ROOT / "sources.json")["entries"][REST]
    check(rest["origin"]=={"id":REST,**{k:original_rest[k] for k in ("version","author","sourceKey","sha256")}},
          "refill provenance")
    check(rest["version"]=="0.1.2" and rest["origin"]["version"]=="0.1.0" and
          set(rest["requires"]["capabilities"])=={"vk.interaction@1","vk.layer.namespaces@1"} and
          read(ROOT / REST / rest["resources"]["interaction/save-point"])=={"schema":1,"refill":"beforeOpen","persistence":"vitals/1"},
          "signed early refill must have its own writer")
    action = read(ROOT / RESET / "content/respec.json")
    check(action["ledgerOnly"] is True, "spend-only reset")
    check(action["schools"] == list(range(5)), "schools")
    shop = read(ROOT / SHOP / "content/catalog.json")
    settings = read(ROOT / SHOP / "mod.json")["settings"]
    check(settings["full_stock_hotkey"] == {"type": "bool", "default": False}, "full-stock opt-in")
    check([(m["digit"], m["full"], m.get("enabledBy")) for m in shop["modes"]] ==
          [(1, False, None), (2, True, "full_stock_hotkey")], "bindings")
    check(shop["automatic"] and shop["extraLimit"] == 128, "extension shelves")
    check(shop["batchLabels"] == ["上一批", "下一批"] and shop["physicalShopBaseline"] is True,
          "physical stock and batch navigation")
    pages = shop["pages"]
    check([p["group"] for p in pages] == [0, 0, 1, 1, 2, 1, 1, 0, 2, 0], "category order")
    check([p["source"] for p in pages] == ["table", "sell", "table", "sell", "table", "table",
                                           "additions", "additions", "additions", "table"], "trade families")
    check([i for i, p in enumerate(pages) if p.get("fullOnly")] == [9], "forge gate")
    ordinary = [(pages[i]["group"], *r) for i in (0, 2, 4) for r in pages[i]["offers"]]
    # Pinned from the signed Good table, sorted canonical numeric tuples
    # (zero-based shop number, goods class, ID, OPEN_CONDITION, OPEN_NUM).
    check(stamp((i, group, item, slot - 10 if slot else 0, minimum)
                for i, progress in enumerate(STAGES)
                for group, item, start, slot, minimum in ordinary if progress >= start) ==
          "476f810d8a12ccafc9858bdb51d2764cfbb6d910b9c881351a7c859148d8937f", "900..929")
    check(stamp((2*i + feather, 1, item, 0, 0)
                for i, progress in enumerate(BOSS) for feather in (0, 1)
                for item, start, slot, minimum in pages[5]["offers"]
                if progress >= start and (feather if slot == 38 else 0) >= minimum) ==
          "e61cb1c60a89cbf00d28427d66d92e03d9ff3388ff165d2966bb6734c95a0864", "950..963")
    check(stamp((0, group, item, 0, 0) for group, item, *_ in ordinary) ==
          "401531b9431e97dce638ba70f03fc73f6623ffa1428c5652966b3e1b5cd33c9d", "966")
    check(stamp((0, 0, item, slot, minimum) for item, start, slot, minimum in pages[9]["offers"] if not start) ==
          "ee688567939bdad8de3d806734bd559d5ca28f053b0dd208a6a73bfcf0c814ff", "968")
    print("PASS 30 ordinary + 14 boss projections, full and forged stock; all three writer declarations")


def signed(args):
    sys.path.insert(0, str(ROOT))
    from assemble import profile
    cases = [("base", []), ("skill", [RESET]), ("ordinary", [SHOP]), ("all", [SHOP]),
             ("both", [SHOP, RESET]), ("reverse", [RESET, SHOP]),
             ("rest", [REST]), ("store-rest", [SHOP, REST]), ("magic-rest", [RESET, REST]),
             ("together", [SHOP, RESET, REST]), ("remount", [REST, RESET, SHOP]),
             ("rest-again", [REST]), ("skill-again", [RESET]), ("store-again", [SHOP]),
             ("disabled", [])]
    branches = {}
    for case, ids in cases:
        knobs = {SHOP: {"full_stock_hotkey": case == "all"}} if SHOP in ids else {}
        lock = profile(args.host, args.base, args.dist, args.out / case, ids, knobs)["lock"]
        for owner, key in [(SHOP, "trade/catalog"), (RESET, "skills/respec"), (REST, "interaction/save-point")]:
            check((lock["resources"].get(key) == owner) == (owner in ids), case + key)
        if SHOP in ids:
            check(lock["settings"][SHOP] == knobs[SHOP], case + " settings")
        branches[case] = lock.get("saveBranch", "")
    check(branches["ordinary"] == branches["all"] and branches["both"] == branches["reverse"], "branch instability")
    check(len({branches[i] for i in ("base", "skill", "ordinary", "both")}) == 4, "writer alias")
    primary = ("base","skill","ordinary","both")
    check(not branches["base"] and all(len(branches[k])==64 for k in primary[1:]),"unsafe writer-set alias")
    for plain,projected in zip(primary,("rest","magic-rest","store-rest","together")):
        check(branches[plain]==branches[projected],"scoped vital writer rerouted "+plain)
    for first,again in (("base","disabled"), ("ordinary","store-again"), ("skill","skill-again"),
                        ("rest","rest-again"), ("together","remount")):
        check(branches[first]==branches[again],"remount drift "+again)
    print("PASS eight combinations, four roots, disabled and remount plans; actual DAT checks are separate")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("host", "base", "dist", "out"):
        parser.add_argument("--" + option, type=Path)
    args = parser.parse_args()
    verify()
    if any(vars(args).values()):
        if not all(vars(args).values()):
            parser.error("supply --host, --base, --dist and a fresh private --out together")
        signed(args)
