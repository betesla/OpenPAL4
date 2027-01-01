"""Check published mirrors, not just the in-memory AST count."""
import argparse
import hashlib
import json
from collections import Counter
from pathlib import Path


def compare(previous,current,audit,directory):
    old={r["id"]:r for r in previous["functions"]}
    rows={r["id"]:r for r in current["functions"]}
    if len(rows)!=len(current["functions"]):
        raise ValueError("Duplicate site ID")
    result=dict(previous=len(old),current=len(rows),retained=len(old.keys()&rows.keys()),
                removed=sorted(old.keys()-rows.keys()),changed=[],supplemental=[],unmatched=[],
                remaining=[s for s in current["skipped"] if s["reason"]!="compiler-generated-or-deleted"])
    for key in sorted(old.keys()&rows.keys()):
        if (old[key]["contract"]!=rows[key]["contract"] or
            set(old[key]["platforms"])-set(rows[key]["platforms"])):
            result["changed"].append(key)
    defs={}
    non=[]
    evidence=Counter()
    if audit.get("unresolved") or audit.get("diagnostics"):
        raise ValueError("Unresolved Clang diagnostics")
    for path,file in audit["files"].items():
        if not path.startswith("game/") or not (directory/path).resolve().is_relative_to(directory.resolve()/"game"):
            raise ValueError("Invalid mirror path")
        for offset,entry in file["bindings"].items():
            if entry["status"]=="not-function":
                non.append(dict(path=path,offset=int(offset),kind=entry["clangKind"],name=entry["name"]))
                continue
            auto=hashlib.sha256((path+"::"+entry["signature"]+"->"+entry["result"]).encode()).hexdigest()[:16]
            if auto in defs:
                raise ValueError("Ambiguous proof")
            defs[auto]=(path,entry)
            evidence["+".join(entry["platforms"]) or "conditional"]+=1
    mirrors={}
    for key,r in sorted(rows.items()):
        if r.get("semantic")!="clang-v1":
            continue
        path,entry=defs.pop(r["autoId"])
        if path!=r["source"] or entry["signature"]!=r["signature"]:
            raise ValueError("Wrong supplemental row")
        if path not in mirrors:
            mirrors[path]=(directory/path).read_bytes()
        marker=("::pal4::mods::weave::Frame pal4_weave_"+key+"{0x"+key+"ULL}").encode()
        if mirrors[path].count(marker)!=len(entry["bodies"]):
            raise ValueError("Wrong mirror site count for "+key)
        result["supplemental"].append(dict(id=key,source=path,signature=r["signature"],
            channels=r["contract"]["channels"],witnesses=entry["platforms"]))
    result["unmatched"]=sorted(defs)
    result["witnesses"]=dict(evidence)
    result["nonDefinitions"]=non
    result["otherAdded"]=len(rows.keys()-old.keys())-sum(s["id"] not in old for s in result["supplemental"])
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("baseline","current","report","out"):
        parser.add_argument("--"+name,type=Path,required=True)
    opts=parser.parse_args()
    data=compare(*(json.loads(p.read_bytes()) for p in (opts.baseline,opts.current,opts.report)),opts.current.parent)
    opts.out.write_text(json.dumps(data,indent=2,ensure_ascii=False)+"\n",encoding="utf-8")
    print({k:len(v) if isinstance(v,list) else v for k,v in data.items()})
    if any(data[k] for k in ("removed","changed","remaining","unmatched")):
        raise SystemExit("Surface differences require review")


if __name__=="__main__":
    main()
