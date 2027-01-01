"""Rebuild an author-level evidence ledger from one freeze, not from PASS text.

"mounted" and "M01" are deliberately separate. Nothing in this tool marks a
whole work as ported. Never pool a successful PC try with a different AVD try.
"""
import argparse
from pathlib import Path
import sys

from compare_battle import read, require, inspect, events
from encounters import jobs, observed_defeat
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from assemble import HERE, sha, save


def catalog(a):
    files = read(a.seal / "seal.json")["files"]
    index = read(a.dist / "index.json")
    pc = read(a.profiles / "receipt.json")
    require(pc["catalog"] == sha(a.dist / "index.json"), "different package index")
    require(pc["host"] == files["windows/pal4_mod.exe"]["sha256"] == index["host"], "different PC CLI")
    require(pc["entries"] == len(index["entries"]), "incomplete desktop matrix")
    require(pc["rollback"] == sha(a.profiles / "conflict/profile.lock"), "conflict rollback changed")
    run = read(a.android_catalog / "run.json")
    require(run["seal"] == sha(a.seal / "seal.json"), "different Android resolver build")
    graph = read(a.android_catalog / "receipt.json")
    require(graph["platform"] == "android-x86_64" and not graph["gameplayVerified"], "not a CLI matrix")
    names = run["profiles"]
    require(set(names) == graph["locks"].keys() and len(set(names)) == len(names), "incomplete Android pass")
    sources = read(HERE / "sources.json")
    known = {**sources["entries"]}
    for path in ["sources", "extra_sources"]:
        for row in read(HERE / "gameplays" / (path + ".json"))["entries"]:
            require(row["id"] not in known, "ambiguous registry ID")
            known[row["id"]] = row
    require(set(index["entries"]) <= known.keys(), "unregistered work")
    ledger = {}
    for name, source in sorted(known.items()):
        dest = dict(author=source["author"], title=source["name"], sourceVersion=source["version"])
        ledger[name] = dest
        if name not in index["entries"]:
            continue
        entry = index["entries"][name]
        origin = entry["origin"]
        require(all(source[k] == origin[k] for k in ["author", "version", "sha256"]), "wrong release: " + name)
        profile = a.profiles / name
        digest = entry["digest"]
        require(sha(a.dist / "packages" / (name + ".p4mod")) == digest ==
                sha(profile / "library" / (name + ".p4mod")), "wrong archive: " + name)
        lock = profile / "profile.lock"
        package = read(lock)["packages"][name]
        require(package["digest"] == digest and package["version"] == entry["version"], "inactive: " + name)
        require(graph["locks"].get(name) == sha(lock), "graph mismatch: " + name)
        dest.update(archive=digest, portVersion=entry["version"], nativeLock=sha(lock))
    return ledger


def outcomes(root, suites, sources, device):
    """A complete attempt must account for every entry, including actual losses."""
    rows = events(root / "results.jsonl")
    require([r["id"] for r in rows] == suites and len(set(suites)) == len(suites),
            "interrupted, duplicate, or reordered batch: " + str(root))
    results = {}
    for row in rows:
        name = row["id"]
        require(name in sources and sources[name] == row["source"], "wrong source row: " + name)
        if "actual" in row:
            require("failure" not in row and "outcome" not in row, "ambiguous result: " + name)
        else:
            require(row.get("failure") and row.get("outcome") in ("defeat", "error"),
                    "missing failure detail: " + name)
            if row["outcome"] == "defeat":
                logs = root / name if device else root / name / "logs"
                require(observed_defeat(logs), "no player evidence of defeat: " + name)
        results[name] = row
    return results


def verify_opening(trace, receipt, expected, casts=1):
    """The route request, player receipt and observed confirmation must agree."""
    require(receipt.get("openingStunt") == expected, "wrong opening receipt")
    require(type(casts) is int and 1 <= casts <= 8 and (expected or casts == 1) and
            type(receipt.get("stuntCasts", 1)) is int and receipt.get("stuntCasts", 1) == casts,
            "wrong opening count")
    rows = events(trace)
    commands = [[row["actor"], row["stunt"]] for row in rows
                if row.get("event") == "requested_stunt_confirm"]
    require(commands == ([expected]*casts if expected else []), "unexpected opening command")
    if casts > 1:
        # Accept a cursor or a directly queued all-target task, never a
        # selector confirmation in isolation or a second target for one cast.
        phases = []
        for row in rows:
            kind = row.get("event")
            if kind == "repeat_combat_stunt":
                phases.append(("repeat", row["cast"]))
            elif kind == "requested_stunt_confirm":
                phases.append(("choose", expected))
            elif kind in ("requested_stunt_target_confirm", "requested_stunt_auto_target"):
                phases.append(("target", [row["actor"],row["stunt"]]))
        plan = [("choose", expected), ("target", expected)]
        require(phases == plan + [item for i in range(2,casts+1)
                                  for item in [("repeat", i), *plan]], "incomplete opening sequence")


def batch(a, pc, android, sources):
    desktop = read(pc / "run.json")
    mobile = read(android / "run.json")
    require(desktop["platform"] == "windows" and mobile["platform"] == "android", "wrong side")
    for k in ("seal", "combatSeed", "attackPointer", "slot", "suites"):
        require(desktop[k] == mobile[k], "different inputs: " + k)
    stunt=desktop.get("openingStunt")
    casts=desktop.get("stuntCasts",1)
    require(stunt==mobile.get("openingStunt") and casts==mobile.get("stuntCasts",1) and
            type(mobile.get("stuntCasts",1)) is int and type(casts) is int and 1<=casts<=8 and
            (stunt or casts==1), "different or invalid opening stunt")
    if stunt is not None:
        require(not desktop["attackPointer"] and isinstance(stunt,list) and len(stunt)==2 and
                all(type(n) is int and 1<=n<=65535 for n in stunt),"invalid opening stunt")
    compact = desktop.get("traceOnly", False)
    require(type(compact) is bool and compact is mobile.get("traceOnly", False), "different trace mode")
    require(desktop["seal"] == sha(a.seal / "seal.json"), "different combat build")
    files = read(a.seal / "seal.json")["files"]
    attempts = [outcomes(root, desktop["suites"], sources, device)
                for device, root in enumerate((pc, android))]
    for name in desktop["suites"]:
        left, right = [side[name] for side in attempts]
        if "failure" in left or "failure" in right:
            def status(row):
                if "failure" in row:
                    return dict(outcome=row["outcome"], detail=row["failure"])
                return dict(outcome="reported-success-not-paired")
            yield name, dict(outcome="not-verified", windows=status(left), android=status(right),
                             source=desktop["slot"], seed=desktop["combatSeed"])
            continue
        profile = a.profiles / name
        windows = inspect(pc / name, profile, False)
        device = inspect(android / name, profile, True)
        require(left["actual"] == windows == device == right["actual"], "different combat: " + name)
        require(windows["source"] == desktop["slot"] and windows["combatSeed"] == desktop["combatSeed"],
                "different source save or seed: " + name)
        require(windows["enemies"] == [[2501, sources[name]["CA_MAX_HP"]]] * 2, "wrong HP: " + name)
        proofs = {}
        for root, field, sealed, log in ((pc, "exe", "windows/pal4-windows-vulkan.exe", "logs/"),
                                         (android, "apk", "android/base.apk", "")):
            receipt = read(root / name / "receipt.json")
            require(receipt[field] == files[sealed]["sha256"], "wrong player: " + name)
            require(receipt.get("traceOnly", False) is compact, "wrong trace receipt: " + name)
            trace = root / name / log / "combat-inputs.jsonl"
            verify_opening(trace, receipt, stunt, casts)
            proofs[field] = sha(trace)
        evidence = dict(raw=proofs, source=windows["source"], seed=windows["combatSeed"],
                        hp=windows["enemies"][0][1], outcome="victory-return")
        if stunt is not None:
            evidence["openingStunt"] = stunt
            if casts>1:evidence["stuntCasts"] = casts
        if "addonParent" in sources[name]:
            evidence["parent"] = sources[name]["addonParent"]
        yield name, evidence


def main(a):
    ledger = catalog(a)
    sources = dict(jobs(a, include_parents=True)) if a.batch else {}
    for pair in a.batch:
        for name, proof in batch(a, *pair, sources):
            key = "unsuccessfulAttempts"
            if proof["outcome"] == "victory-return":
                key = "addonEncounters" if "parent" in proof else "encounters"
            ledger[name].setdefault(key, []).append(proof)
    graphs = sum("nativeLock" in v for v in ledger.values())
    battles = sum("encounters" in v for v in ledger.values())
    addons = sum("addonEncounters" in v for v in ledger.values())
    unsuccessful = sum(len(v.get("unsuccessfulAttempts", [])) for v in ledger.values())
    require(not a.out.exists(), "provide a new output path")
    save(a.out, dict(seal=sha(a.seal / "seal.json"), catalog=sha(a.dist / "index.json"),
                     registered=len(ledger), samePlan=graphs, sameEncounter=battles, sameAddonEncounter=addons,
                     unsuccessfulAttempts=unsuccessful, entries=ledger))
    print("registered", len(ledger), "same native plan", graphs, "same M01 victory and return", battles,
          "paired add-ons", addons, "unsuccessful attempts", unsuccessful)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for field in ("seal", "dist", "profiles", "android-catalog", "out"):
        p.add_argument("--" + field, type=Path, required=True)
    p.add_argument("--batch", nargs=2, type=Path, action="append", default=[], metavar=("PC", "AVD"))
    p.add_argument("--projects", nargs="+", type=Path, default=[])
    p.add_argument("--addon", action="append", help="include a specific parent-dependent profile")
    p.set_defaults(only=None)
    main(p.parse_args())
