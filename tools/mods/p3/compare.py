"""Compare two immutable SDK snapshots. No Clang, engine build, or VM required."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from native_surface import ROOT, positional, reflection_breaks
from weave.frames import identity
from weave.semantic_frames import loan_upgrade
sys.path.append(str(HERE.parent / "weave"))
from semantic_sdk import check, compare, report
from semantic_build import digest


def side(directory, explicit):
    if explicit:
        return explicit
    for candidate in (directory/"semantic.json", directory.parent/"semantic.json"):
        if candidate.is_file():
            return candidate
    raise ValueError("missing semantic.json for " + str(directory))


def verify_native(doc, path):
    """The compiled compatibility list must agree with the public frame contract."""
    records={r["id"]:r for r in doc["functions"] if not r.get("retired")}
    for line in path.read_text(encoding="utf8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        match=re.fullmatch(r'\s*\{0x([0-9a-f]{16})ULL,0x[0-9a-f]+ULL,(?:true|false),(?:true|false),'
                           r'"([0-9a-f]{64})",([0-4]),"([0-9a-f]*)"(?:,"([0-9a-f,]+)")?\},',line)
        if not match or match[1] not in records:
            raise ValueError("unknown or duplicate compiled native site: "+line[:60])
        key,token,mode,typed,compat=match.groups()
        row=records.pop(key)
        expected=digest(json.dumps(row["contract"],sort_keys=True,separators=(",",":")).encode())
        if expected!=token:
            raise ValueError("compiled V1 drift: "+key)
        frame=row.get("frame")
        if frame:
            t=identity(dict(row,frame=dict(frame)))
            flags=1 if frame["replace"] else 4 if "borrowFrom" in frame else 2 if frame["phases"]==["before"] else 3
            prior=",".join(frame.get("compatibleFingerprints",[]))
        else:
            t,flags,prior="",0,""
        if (typed,int(mode),compat or "")!=(t,flags,prior):
            raise ValueError("compiled frame drift: "+key)
    if records:
        raise ValueError("missing native sites: "+str(list(records)[:4]))


def read(directory, path, live=False):
    catalog = (directory/"functions.json").read_bytes()
    doc = json.loads(catalog)
    inputs = json.loads((directory/"inputs.json").read_bytes())
    platforms = json.loads((directory/"selection.json").read_bytes())
    db = json.loads(path.read_bytes())
    check(db, catalog)
    if set(inputs) != set(platforms) or set(db["files"]) != {"game/"+k for k in inputs}:
        raise ValueError("selection/input/semantic paths differ: " + str(directory))
    bad = []
    for p, sha in inputs.items():
        file = db["files"]["game/"+p]
        if sha != file["sourceHash"] or sorted(platforms[p]) != sorted(file["platforms"]):
            bad.append(p)
        elif live:
            source = (ROOT/"game"/p).resolve()
            if not source.is_relative_to(ROOT/"game") or digest(source.read_bytes()) != sha:
                bad.append(p)
    if bad or db["changed"]:
        raise ValueError("snapshot mismatch: " + str((bad or db["changed"])[:10]))
    outputs = directory/"outputs.json"
    if outputs.is_file():
        for relative, sha in json.loads(outputs.read_bytes()).items():
            artifact = (directory/relative).resolve()
            if not artifact.is_relative_to(directory.resolve()) or digest(artifact.read_bytes()) != sha:
                raise ValueError("mirror output mismatch: " + relative)
    if (directory/"native_sites.inc").is_file():
        verify_native(doc,directory/"native_sites.inc")
    return catalog, doc, inputs, platforms, db


def abi(old, current):
    new = {r["id"]: r for r in current["functions"]}
    errors, upgrades = [], []
    for prior in old["functions"]:
        key = prior["id"]
        row = new.get(key)
        if row is None:
            errors.append([key, "missing"])
            continue
        if row["contract"] != prior["contract"] or row["sites"] != prior["sites"]:
            errors.append([key, "v1 contract/target/fingerprint"])
        if set(prior["platforms"]) - set(row["platforms"]):
            errors.append([key, "platform"])
        if prior.get("retired") != row.get("retired"):
            errors.append([key, "retirement"])
        before = prior.get("frame")
        after = row.get("frame")
        if after:
            copy = dict(row,frame=dict(after))
            identity(copy)
            if copy["frame"] != after:
                errors.append([key, "invalid frame identity"])
        if not before:
            continue
        if not after:
            errors.append([key, "missing frame"])
        elif positional(before) != positional(after):
            if (row.get("evidence") != "clang-address" or
                not loan_upgrade(positional(before), positional(after)) or
                after.get("compatibleFingerprints") != [before["fingerprint"]]):
                errors.append([key, "frame shape/fingerprint"])
            else:
                upgrades.append(key)
    errors.extend(reflection_breaks(old, current.get("types", {})))
    return errors, upgrades


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("baseline", "sdk", "out"):
        parser.add_argument("--"+key, required=True, type=Path)
    parser.add_argument("--baseline-semantic", type=Path)
    parser.add_argument("--semantic", type=Path)
    parser.add_argument("--live", action="store_true", help="verify new inputs against this checkout as well")
    opts = parser.parse_args()
    base, prior, old_files, old_platforms, before = read(opts.baseline, side(opts.baseline,opts.baseline_semantic))
    _, current, files, platforms, db = read(opts.sdk, side(opts.sdk,opts.semantic), opts.live)
    migration = compare(db, base)
    errors, upgrades = abi(prior,current)
    common = old_files.keys() & files.keys()
    changes = dict(added=sorted(files.keys()-old_files.keys()),removed=sorted(old_files.keys()-files.keys()),
                   changed=sorted(p for p in common if files[p]!=old_files[p]),
                   platforms=sorted(p for p in common if sorted(old_platforms[p])!=sorted(platforms[p])))
    targets = db["sites"].keys() & before["sites"].keys()
    semantic = dict(lost={}, gained={}, changedKinds=[])
    for key in sorted(targets):
        a, b = before["sites"][key], db["sites"][key]
        if set(a["observed"]) - set(b["observed"]):
            semantic["lost"][key] = sorted(set(a["observed"]) - set(b["observed"]))
        if set(b["observed"]) - set(a["observed"]):
            semantic["gained"][key] = sorted(set(b["observed"]) - set(a["observed"]))
        if a["resultKinds"]!=b["resultKinds"]:
            semantic["changedKinds"].append(key)
    by_origin = Counter(db["sites"][k].get("generatorEvidence","other") for k in migration["gainedReplace"])
    result = dict(baseline=report(before), current=report(db), files=changes, migration=migration,
                  gainedByEvidence=dict(by_origin), compatibleUpgrades=upgrades, abiErrors=errors,
                  semanticDelta=semantic)
    opts.out.parent.mkdir(parents=True,exist_ok=True)
    opts.out.write_text(json.dumps(result,indent=2,ensure_ascii=False)+"\n",encoding="utf8")
    print(json.dumps(dict(previous=result["baseline"]["sdk"]["replace"],
                          current=result["current"]["sdk"]["replace"], gainedByEvidence=dict(by_origin),
                          upgraded=len(upgrades), abiErrors=len(errors),lostWitnesses=len(semantic["lost"]))))
    if errors or migration["lostFrameFingerprints"] or migration["lostReplace"] or semantic["lost"]:
        raise SystemExit("P3 regression; see " + str(opts.out))


if __name__=="__main__":
    main()
