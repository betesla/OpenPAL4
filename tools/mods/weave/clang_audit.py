"""Generate supplemental Clang witnesses for skipped native_surface definitions."""
import argparse
from collections import defaultdict
import json
from pathlib import Path

from clang_scan import ROOT, collect, digest, schedule


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline",type=Path,required=True)
    parser.add_argument("--android",type=Path,required=True)
    parser.add_argument("--pc",type=Path,required=True)
    parser.add_argument("--out",type=Path,required=True)
    parser.add_argument("--jobs",type=int,choices=(1,2),default=2)
    parser.add_argument("--cache",type=Path)
    parser.add_argument("--assemble-only",action="store_true",
                        help="Reconcile an existing local scan after reviewing its diagnostics")
    parser.add_argument("--only",choices=("android","windows"))
    parser.add_argument("--source",action="append",help="Only re-scan named game/... paths")
    opts=parser.parse_args()
    cache=opts.cache or opts.out.with_suffix(".asts")
    previous=json.loads(opts.baseline.read_bytes())
    paths=defaultdict(list)
    for row in previous["skipped"]:
        if row["reason"]!="compiler-generated-or-deleted":
            paths[row["source"]].append(row)
    for path in paths:
        if not path.startswith("game/") or not (ROOT/path).resolve().is_relative_to(ROOT/"game"):
            raise ValueError("Unexpected source "+path)
    work=schedule(sorted(paths),opts.android.resolve(),opts.pc.resolve(),cache)
    if not opts.assemble_only:
        inputs=set(paths)
        if opts.source:
            inputs.intersection_update(opts.source)
            if not inputs:
                raise ValueError("No selected baseline sources")
        collect([w for w in work if inputs.intersection(w[2]) and
                 (not opts.only or opts.only==w[0] or opts.only=="windows" and w[0]=="conditional")],opts.jobs)
    info=defaultdict(list)
    for platform,tu,targets,args,file in work:
        records=json.loads(file.read_bytes())
        for path in targets:
            record=records[path]
            if (record["tu"]!=tu or record["platform"]!=platform or
                record["commandHash"]!=digest(json.dumps(args).encode()) or
                record["sourceHash"]!=digest((ROOT/path).read_bytes())):
                raise ValueError(f"Stale Clang evidence: {path} ({platform}); refresh this source")
            info[path].append(record)
    from clang_reconcile import reconcile
    result=reconcile(paths,info)
    old_ids={r["id"] for r in previous["functions"]}
    if old_ids.intersection(result["added"]):
        raise ValueError("Supplement overlaps a previously published ID")
    incomplete=result["unresolved"] or result["diagnostics"]
    output=opts.out.with_suffix(".incomplete.json") if incomplete else opts.out
    temp=output.with_suffix(".tmp")
    temp.write_text(json.dumps(result,indent=2,ensure_ascii=False)+"\n",encoding="utf-8")
    temp.replace(output)
    print(json.dumps(result["summary"],indent=2))
    if incomplete:
        raise SystemExit(f"Incomplete audit; inspect {output} before publishing")


if __name__=="__main__":
    main()
