"""Incrementally refresh source-locked Clang supplements; do not change legacy IDs."""
import argparse
from collections import Counter
from weave import weave
import json
from pathlib import Path
from clang_scan import ROOT, collect, digest, schedule
from clang_reconcile import reconcile


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("report", "pc", "android", "out"):
        cli.add_argument("--" + name, required=True, type=Path)
    cli.add_argument("--jobs", type=int, default=1, choices=(1,2))
    cli.add_argument("--audit-additions", action="store_true",
                     help="re-audit new omissions while preserving every previous supplementary signature")
    opts = cli.parse_args()
    doc = json.loads(opts.report.read_bytes())
    changed = {}
    for path, file in doc["files"].items():
        if not (ROOT/path).resolve().is_relative_to(ROOT/"game"):
            raise ValueError(path)
        if digest((ROOT/path).read_bytes()) != file["sourceHash"]:
            changed[path] = list(file["bindings"].values())
    print("refresh", sorted(changed), flush=True)
    if changed:
        jobs = schedule(changed,opts.android.resolve(),opts.pc.resolve(),opts.out.with_suffix(".refresh"))
        collect(jobs,opts.jobs)
        readings = {path:[] for path in changed}
        for job in jobs:
            for key, result in json.loads(job[-1].read_bytes()).items():
                readings[key].append(result)
        audit = changed
        if opts.audit_additions:
            audit = {}
            for path in changed:
                omitted = []
                weave((ROOT / path).read_bytes(), path,
                      inspect_skip=lambda node, reason: omitted.append({"reason": reason}))
                audit[path] = omitted
        new = reconcile(audit,readings)
        if new["unresolved"] or new["diagnostics"]:
            raise ValueError((new["unresolved"],new["diagnostics"]))
        for path,old in changed.items():
            def identities(rows):
                return sorted((r["signature"], r["result"]) for r in rows if r["status"]=="definition")
            current = list(new["files"][path]["bindings"].values())
            previous, fresh = Counter(identities(old)), Counter(identities(current))
            if previous - fresh or (fresh != previous and not opts.audit_additions):
                raise ValueError(f"{path}: changed supplementary identity set; regenerate the primary audit")
            if opts.audit_additions:
                def excluded(rows):
                    return Counter((r["status"], r["reason"], r.get("name"), r.get("clangKind"))
                                   for r in rows if r["status"] != "definition")
                if excluded(old) != excluded(current):
                    raise ValueError(f"{path}: changed exclusion; regenerate the primary audit")
                for (signature, result), count in (fresh - previous).items():
                    print("audited addition", path, signature, result, count, flush=True)
        for key, value in new["added"].items():
            existing = doc.get("added", {}).get(key)
            if existing and (existing["source"], existing["signature"]) != (value["source"], value["signature"]):
                raise ValueError(f"Ambiguous semantic ID: {key}")
        if "added" in doc:
            doc["added"].update(new["added"])
        doc["files"].update(new["files"])
        if any(digest((ROOT/k).read_bytes()) != f["sourceHash"] for k,f in doc["files"].items()):
            raise ValueError("concurrent source change")
    opts.out.parent.mkdir(parents=True,exist_ok=True)
    temp = opts.out.with_suffix(".tmp")
    temp.write_text(json.dumps(doc,ensure_ascii=False),encoding="utf8")
    temp.replace(opts.out)


if __name__ == "__main__":
    main()
