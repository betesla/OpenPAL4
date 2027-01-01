"""Query a P2 semantic SDK sidecar and audit its catalog/capability coverage."""
import argparse
from collections import Counter
import json
from pathlib import Path
from semantic_build import CONSUMERS, digest, site


def qualifies(row, capability, platform=None):
    if platform and platform not in row["platforms"]:
        return False
    if capability == "retired":
        return bool(row["retired"])
    if row["retired"]:
        return False
    if capability == "unresolved":
        requested = {platform} if platform else set(row["platforms"])
        return row["status"] != "matched" or not requested <= set(row["observed"])
    return {"active": True, "frame": bool(row["frame"]), "v1": bool(row["v1"]),
            "replace": row["replace"], "lifecycle": row["lifecycle"],
            "nonreplace": not row["replace"]}[capability]


def summary(rows):
    rows = list(rows)
    active = [r for r in rows if not r["retired"]]
    return dict(total=len(rows), active=len(active), retired=len(rows)-len(active),
                replace=sum(r["replace"] for r in active),
                nonreplace=sum(not r["replace"] for r in active),
                lifecycle=sum(r["lifecycle"] for r in active),
                v1Replace=sum("replace" in r["v1"] for r in active),
                frameReplace=sum("replace" in r["frame"] for r in active),
                bothReplace=sum("replace" in r["v1"] and "replace" in r["frame"] for r in active),
                frame=sum(bool(r["frame"]) for r in active),
                v1=sum(bool(r["v1"]) for r in active),
                resultTransform=sum(r["resultTransform"] for r in active),
                borrowFrom=sum(r["borrowFrom"] is not None for r in active),
                restrictions=dict(Counter(r["restriction"] for r in active if r["restriction"])),
                generatorEvidence=dict(Counter(r["generatorEvidence"] for r in active if r.get("generatorEvidence"))),
                returnPolicies=dict(Counter(r["returnPolicy"] for r in active if r.get("returnPolicy"))),
                codecs=dict(Counter(r["valueCodec"] for r in active if r.get("valueCodec"))),
                statuses=dict(Counter(r["status"] for r in rows)),
                noReplacement=dict(Counter(r["reason"] for r in active if not r["replace"])))


def report(db):
    rows = db["sites"].values()
    units = db["translationUnits"]
    result = dict(catalogHash=db["catalogHash"], complete=db["complete"], files=len(db["files"]),
                  observedFiles=sum(bool(f["observed"]) for f in db["files"].values()),
                  translationUnits=sum(not t.get("consumer") for t in units),
                  consumers=sum(bool(t.get("consumer")) for t in units),
                  failed=sum(bool(t.get("errors")) for t in units),
                  changed=db["changed"], sdk=summary(rows),
                  unresolved=sum(qualifies(r, "unresolved") for r in rows), platforms={})
    for platform in sorted({p for r in rows for p in r["platforms"]}):
        selected = [r for r in rows if platform in r["platforms"]]
        witnessed = [r for r in selected if r["status"] == "matched" and platform in r["observed"]]
        result["platforms"][platform] = dict(advertised=summary(selected), witnessed=summary(witnessed))
    return result


def compare(db, baseline):
    """Separate capability migration from signature ABI comparisons in native_surface."""
    old = {r["id"]: r for r in json.loads(baseline)["functions"]}
    current = db["sites"]
    shared = sorted(old.keys() & current.keys())
    def before(key):
        r = old[key]
        return bool(not r.get("retired") and (r["replace"] or (r.get("frame") or {}).get("replace")))
    def preserved(key):
        prior = old[key].get("frame") or {}
        expected = {prior.get("fingerprint"), *prior.get("compatibleFingerprints", [])} - {None, ""}
        return expected <= {current[key]["fingerprint"], *current[key].get("compatibleFingerprints", [])}
    return dict(baselineHash=digest(baseline), removed=sorted(old.keys() - current.keys()),
                lostFrameFingerprints=[k for k in shared if not preserved(k)],
                added=sorted(current.keys() - old.keys()),
                retired=[k for k in shared if current[k]["retired"] and not old[k].get("retired")],
                gainedReplace=[k for k in shared if not before(k) and current[k]["replace"]],
                lostReplace=[k for k in shared if before(k) and not current[k]["replace"]],
                declaredResultChanged=[k for k in shared if not current[k]["retired"] and
                    old[k].get("declaredResult", old[k]["return"]) != current[k]["declaredResult"]])


def check(db, catalog=None):
    if db["format"] != 1 or not db["complete"] or not db["translationUnits"]:
        raise ValueError("incomplete semantic database")
    units = {(e["tu"], e["platform"]) for e in db["translationUnits"] if not e.get("errors")}
    expected = {(p, t) for p, f in db["files"].items() if p.endswith((".cpp", ".cc")) for t in f["platforms"]}
    if db.get("consumers"):
        expected.update((p, t) for p, platforms in CONSUMERS.items() if p not in db["files"] for t in platforms)
    if units != expected or len(units) != len(db["translationUnits"]):
        raise ValueError("incomplete TU graph")
    for key, row in db["sites"].items():
        defs = db["files"][row["source"]]["definitions"]
        ids = row["definitionIndices"]
        if any(i < 0 or i >= len(defs) for i in ids) or (row["status"] == "matched" and not ids):
            raise ValueError("invalid definition link " + key)
        if row["retired"] and (row["v1"] or row["frame"] or ids or row["replace"]):
            raise ValueError("active tombstone " + key)
        if bool("replace" in row["v1"] or "replace" in row["frame"]) != row["replace"]:
            raise ValueError("capability mismatch " + key)
        if row.get("generatorEvidence") and (not row["frame"] or row["status"]!="matched" or
                    set(row["observed"])!={"android","windows"}):
            raise ValueError("unproven semantic frame " + key)
        if key == "5cb789ace7157699" and (row["declaredResult"] != "ALsizei" or row["lifecycle"]):
            raise ValueError("Fill return type")
        if key in ("d758bc0b63a7b4c4", "ec48d437fc444173") and row["retired"] != "exception-handler":
            raise ValueError("active exception handler " + key)
    if catalog is not None:
        if db["catalogHash"] != digest(catalog):
            raise ValueError("catalog hash mismatch")
        rows = json.loads(catalog)["functions"]
        if len(rows) != len(db["sites"]) or {r["id"] for r in rows} != set(db["sites"]):
            raise ValueError("catalog coverage mismatch")
        for row in rows:
            src = row["source"]
            if site(row, db["files"][src], src in db["changed"]) != db["sites"][row["id"]]:
                raise ValueError("catalog drift " + row["id"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("db", type=Path)
    parser.add_argument("query", nargs="?", help="ID, name, or source path substring")
    parser.add_argument("--platform", choices=["windows", "android"])
    parser.add_argument("--capability", choices=["active", "replace", "frame", "lifecycle", "retired",
                                                  "v1", "nonreplace", "unresolved"])
    parser.add_argument("--limit", default=10, type=int)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--baseline", type=Path, help="include stable ID migration against an older SDK")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--catalog", type=Path, help="also verify exact functions.json and recompute links")
    args = parser.parse_args()
    db = json.loads(args.db.read_bytes())
    if args.check or args.catalog:
        check(db, args.catalog.read_bytes() if args.catalog else None)
    result = report(db)
    if args.baseline:
        result["migration"] = compare(db, args.baseline.read_bytes())
        if args.check and result["migration"]["removed"]:
            raise ValueError("stable IDs missing; retain explicit tombstones")
        if args.check and result["migration"]["lostFrameFingerprints"]:
            raise ValueError("frame fingerprints missing; retain compatible contracts")
    if args.report:
        args.report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    if args.query or args.platform or args.capability:
        found = []
        for key, row in db["sites"].items():
            if args.query and args.query.lower() not in (key + " " + row["signature"] + " " + row["source"]).lower():
                continue
            if args.platform and args.platform not in row["platforms"]:
                continue
            if args.capability and not qualifies(row, args.capability, args.platform):
                continue
            defs = db["files"][row["source"]]["definitions"]
            found.append(dict(id=key, **row, definitions=[defs[i] for i in row["definitionIndices"]
                              if not args.platform or args.platform in defs[i]["platforms"]]))
        result = dict(matches=len(found), sites=found[:max(0, args.limit)])
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
