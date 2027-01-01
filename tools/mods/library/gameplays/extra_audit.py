"""Classify remaining gameplay content. Fetch only signed script source members (never sound or music)."""
from pathlib import Path
import argparse
import collections
import functools
import json
import re
import extra_fetch as ef
from upstream import check,HERE,sha

def inspect_database(row,files,cache,offline,base):
    from convert import parse
    tables={}
    for f in files:
        if not f["path"].lower().startswith("gamedata/database/"):continue
        name=next(n for n in base if f["path"].lower().endswith("/"+n.lower()))
        raw=ef.tagged_source(cache,row,f,offline)
        for key,table in parse(raw)["tables"].items():
            old=base[name]["tables"][key]["rows"]
            new=table["rows"]
            if old==new:continue
            ids={r[0] for r in new}
            tables[key]=dict(rows=len(new),nonzeroKeys=len(ids-{0}),
                             absentKeys=sorted({r[0] for r in old}-ids))
    return tables


@functools.lru_cache(maxsize=4096)
def original_scene(root,relative):
    file=(root/relative).resolve()
    check(file.is_relative_to(root),"unsafe scene path")
    return sha(file.read_bytes()) if file.is_file() else None


def scenes(stock,files):
    result=collections.Counter()
    root=(stock/"scenedata").resolve(strict=True)
    for rec in files:
        parts=rec["path"].split("/")
        if [i.lower() for i in parts[:3]]!=["gamedata","editdata","scene"]:continue
        digest=original_scene(root,"/".join(parts[3:]))
        result["absent" if not digest else "same" if digest==rec["sha256"] else "changed"]+=1
    return result


def analyze(cache,offline,db=None,stock=None):
    original_scene.cache_clear()
    if db:
        from extra import baselines
        base=baselines(db)
    catalog=(HERE.parents[3]/"game/core/scripting/game_function_catalog.inc").read_text("utf8")
    known=set(re.findall(r"\b(gi\w+)\(",catalog))
    results=[]
    for x in ef.RELEASES:
        info=dict(id=x["id"],version=x["version"],kind=x["kind"])
        if x["kind"]=="archive":
            m=ef.tagged_manifest(cache,x,offline)
            tally=collections.Counter()
            source=[]
            for rec in m["files"]:
                path=rec["path"].lower()
                tally[path.split("/")[1]]+=1
                if not path.startswith("gamedata/editdata/script/") or "music" in path:continue
                raw=ef.tagged_source(cache,x,rec,offline)
                module=dict(name=rec["path"],sha256=sha(raw),size=len(raw))
                if path.endswith((".cs",".csb")):
                    check(raw.startswith(b"// Structured"),"source kind drift")
                    code=raw.decode("gbk",errors="replace")
                    api=set(re.findall(r"\b(gi\w+)\s*\(",code))
                    module.update(kind="text",functions=len(re.findall(r"(?m)^void\s+\w+\s*\(",code)),
                                  api=sorted(api),unmatched=sorted(api-known),replacementChars=code.count("\ufffd"))
                else:module.update(kind="index")
                source.append(module)
            info.update(groups=tally,scripts=source)
            if db:info["tables"]=inspect_database(x,m["files"],cache,offline,base)
            if stock:info["scenes"]=scenes(stock,m["files"])
        elif x["kind"]=="assets":info.update(project="projects/"+x["id"])
        elif x["kind"]=="inherits":info.update(base=x["base"],minVersion=x["minVersion"])
        results.append(info)
    return results


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cache",type=Path,required=True)
    p.add_argument("--out",type=Path,required=True)
    p.add_argument("--offline",action="store_true")
    p.add_argument("--db",type=Path)
    p.add_argument("--stock",type=Path)
    args=p.parse_args()
    data=analyze(args.cache,args.offline,args.db,args.stock)
    args.out.write_text(json.dumps(data,ensure_ascii=False,indent=2)+"\n","utf8")
    scripts=[e for r in data for e in r.get("scripts",[]) if e["kind"]=="text"]
    print(len(data),"releases",len(scripts),"script texts",sum(e["functions"] for e in scripts),"void declarations")
    print("unmatched lexical calls",sorted({x for s in scripts for x in s["unmatched"]}))
