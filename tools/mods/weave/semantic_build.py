"""Assemble Clang TU witnesses and an SDK catalog without importing libclang."""
import argparse
from bisect import bisect_left
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[3]

# Unwoven real consumers of inline APIs not necessarily included by selected TUs.
# Their definitions are not added to the SDK or to the selected source count.
CONSUMERS = {
    "game/app/mods/chapter_extensions.cpp": ["android", "windows"],
    "game/app/mods/render_session.cpp": ["android", "windows"],
    "launcher/ports/android/jni/launcher_mod_jni.cpp": ["android"],
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def collect(selection, directory, consumers=False):
    files = {}
    jobs = []
    for name, platforms in sorted(selection.items()):
        path = "game/" + name
        source = (ROOT / path).resolve()
        if not source.is_relative_to(ROOT / "game"):
            raise ValueError(name)
        files[path] = dict(sourceHash=digest(source.read_bytes()), platforms=platforms,
                           definitions={}, aliases={}, observed=[])
        if name.endswith((".cpp", ".cc")):
            jobs.extend((path, p) for p in sorted(platforms))
    if consumers:
        jobs.extend((p, t) for p, targets in CONSUMERS.items() if p not in files for t in targets)
    audit = []
    for path, platform in jobs:
        entry = dict(tu=path, platform=platform)
        if path not in files:
            entry["consumer"] = True
        audit.append(entry)
        part = directory / (platform + "-" + digest(path.encode())[:20] + ".json")
        if not part.exists():
            entry["errors"] = ["not scanned"]
            continue
        record = json.loads(part.read_bytes())
        if record["tu"] != path or record["platform"] != platform:
            raise ValueError(part)
        entry["commandHash"] = record["commandHash"]
        errors = list(record["errors"])
        source_hash = files[path]["sourceHash"] if path in files else digest((ROOT/path).read_bytes())
        if record.get("tuHash") and record["tuHash"] != source_hash:
            errors.append("TU changed: " + path)
        for key, data in record["files"].items():
            if key in files and data["sourceHash"] != files[key]["sourceHash"]:
                errors.append("stale: " + key)
        if errors:
            entry["errors"] = errors
            continue
        for key, data in record["files"].items():
            if key not in files:
                continue
            target = files[key]
            if platform not in target["observed"]:
                target["observed"].append(platform)
            for field in ("definitions", "aliases"):
                for row in data[field]:
                    fingerprint = json.dumps(row, sort_keys=True)
                    target[field].setdefault(fingerprint, set()).add(platform)
    for path, data in files.items():
        data["observed"].sort()
        for field in ("definitions", "aliases"):
            rows = [dict(json.loads(k), platforms=sorted(v)) for k, v in sorted(data[field].items())]
            data[field] = sorted(rows, key=lambda row: (row["line"], row.get("body", 0)))
        if data["definitions"]:
            source = (ROOT / path).read_bytes()
            if digest(source) != data["sourceHash"]:
                raise ValueError("source changed during assembly: " + path)
            newlines = [m.start() for m in re.finditer(b"\n", source)]
            for d in data["definitions"]:
                d["bodyLine"] = 1 + bisect_left(newlines, d["body"])
    return files, audit


def short_name(signature):
    # Nested function declarators and anonymous namespaces must not hide the actual name.
    text = signature.replace("operator()", "operator_call")
    while "(" in text:
        old = text
        text = re.sub(r"\([^()]*\)", "@", text)
        if text == old:
            break
    return text.rsplit("::", 1)[-1].split("@", 1)[0].replace("operator_call", "operator()").strip()


def simple(name):
    return re.sub(r"\s", "", name).split("<", 1)[0] if not name.startswith("operator") else name.replace(" ", "")


def matches(row, defs, changed):
    name = simple(short_name(row["signature"]))
    candidates = [i for i, d in enumerate(defs) if simple(d["name"]) == name
                  and set(row["platforms"]).intersection(d["platforms"])]
    lines = {row["line"], *row.get("variants", [])}
    exact = [i for i in candidates if any(defs[i]["line"] <= ln <= defs[i]["bodyLine"] for ln in lines)]
    relocated = not exact
    if not exact and changed:
        # Old locations cannot prove a new ABI. Only offer unique same-name+signature hints.
        exact = candidates
    if not exact:
        return [], "no-ast-match"
    types = row["contract"]["parameters"]
    def norm(t):
        return re.sub(r"\s|(?:\w+::)+", "", t)
    def compatible(i):
        args = defs[i]["parameters"]
        return len(args) == len(types) and all(norm(t) in {norm(p["spelling"]), norm(p["canonical"])}
                                               for t, p in zip(types, args))
    def ambiguous(ids):
        return len({(defs[i]["start"], defs[i]["body"]) for i in ids}) > len(lines)
    if ambiguous(exact):
        owner = row["signature"].split("::" + name + "(")[0].rsplit("::", 1)[-1]
        scoped = [i for i in exact if defs[i]["owner"] == owner]
        if scoped:
            exact = scoped
    if ambiguous(exact):
        const = bool(re.search(r"\)const", row["signature"]))
        exact = [i for i in exact if defs[i]["constMethod"] == const]
    if ambiguous(exact) or relocated:
        exact = [i for i in exact if compatible(i)]
        if not exact or ambiguous(exact):
            return [], "ambiguous"
    if not exact:
        return [], "ambiguous"
    return exact, "relocated-hint" if relocated else "matched"


def site(row, data, changed):
    defs = data["definitions"]
    frame = row.get("frame") or {}
    retired = row.get("retired", "")
    if row["source"] == "game/app/sdl/main.cpp" and short_name(row["signature"]) == "catch":
        retired = "exception-handler"
    ids, status = ([], "retired") if retired else matches(row, defs, changed)
    result = row.get("declaredResult", row["return"])
    if (row["id"] == "5cb789ace7157699" and result == "constructor/destructor"
            and short_name(row["signature"]) == "Fill"):
        result = "ALsizei"
    lifetime = result == "constructor/destructor" and not retired
    v1 = sorted(row["sites"]) if not retired else []
    v2 = sorted(frame.get("phases", [])) if not retired else []
    replace = bool(not retired and (row["replace"] or frame.get("replace")))
    witnesses = sorted({p for i in ids for p in defs[i]["platforms"] if p in row["platforms"]})
    kinds = sorted({defs[i]["result"]["kind"] for i in ids})
    restriction = row.get("restriction", "")
    reason = ("retired:" + retired if retired else "lifetime" if lifetime else
              "" if replace else restriction if restriction else status if status != "matched" else
              "macro-body" if any(not defs[i]["literal"] for i in ids) else
              "no-replace:" + "|".join(kinds))
    return dict(source=row["source"], line=row["line"], signature=row["signature"], declaredResult=result,
                platforms=row["platforms"], observed=witnesses, definitionIndices=ids, status=status,
                retired=retired, lifecycle=lifetime, replace=replace, reason=reason,
                v1=v1, frame=v2, fingerprint=frame.get("fingerprint", ""),
                restriction=restriction, resultKinds=kinds,
                **({"generatorEvidence":row["evidence"]} if row.get("evidence") else {}),
                **{k:frame[k] for k in ("compatibleFingerprints","valueCodec","returnPolicy") if k in frame},
                borrowFrom=frame.get("borrowFrom"), resultTransform=bool(row.get("resultTransform") and not retired))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("selection", "catalog", "out"):
        parser.add_argument("--" + key, required=True, type=Path)
    parser.add_argument("--parts", type=Path)
    parser.add_argument("--consumers", action="store_true", help="include auxiliary real header consumers")
    parser.add_argument("--partial", action="store_true", help="Allow diagnostic output for incomplete runs")
    opts = parser.parse_args()
    files, audit = collect(json.loads(opts.selection.read_bytes()), opts.parts or opts.out.with_suffix(".parts"), opts.consumers)
    failed = [r for r in audit if r.get("errors")]
    print("TU", len(audit), "failed", len(failed), failed[:1])
    if failed and not opts.partial:
        raise SystemExit("incomplete or stale TU: rerun semantic_scan.py --resume")
    catalog = opts.catalog.read_bytes()
    old = opts.catalog.with_name("inputs.json")
    hashes = json.loads(old.read_bytes()) if old.exists() else {}
    changed = sorted(p for p, f in files.items() if p[5:] in hashes and hashes[p[5:]] != f["sourceHash"])
    rows = json.loads(catalog)["functions"]
    sites = {r["id"]: site(r, files[r["source"]], r["source"] in changed) for r in rows}
    if len(sites) != len(rows):
        raise ValueError("duplicate catalog ids")
    db = dict(format=1, catalogHash=digest(catalog), changed=changed, complete=not failed, consumers=opts.consumers,
              translationUnits=audit, files=files, sites=sites)
    tmp = opts.out.with_suffix(".tmp")
    tmp.write_text(json.dumps(db, separators=(",", ":")), encoding="utf8")
    tmp.replace(opts.out)
    print("files", len(files), "sites", len(sites), "changed", len(changed))


if __name__ == "__main__":
    main()
