"""Join byte ranges to the existing parser's omissions, never to unrelated definitions."""
from collections import Counter
import hashlib
import re

from clang_commands import ROOT
from weave import parents, text, weave


def shape(value):
    value=re.sub(r"\s*([*&<>,:])\s*",r"\1"," ".join(value.split()))
    if re.search(r"(?i)(?:[a-z]:[\\/]| at [/\\]|:\d+:\d+)",value):
        raise ValueError("location-dependent type")
    return value


def signature(entry,source,node):
    scopes=[shape(s) for s in entry["scopes"]]
    if entry["local"]:
        scopes.append("local")
        # Named callback slots distinguish otherwise identical local classes
        # in two lambda handlers. Never number callbacks by source order.
        for a in parents(node):
            if a.type=="function_definition":
                break
            if a.type=="assignment_expression":
                lhs=a.child_by_field_name("left")
                field=lhs.child_by_field_name("field") if lhs else None
                if field and field.type=="field_identifier":
                    scopes.append(text(source,field))
                    break
    args=",".join(shape(ty) for _,ty,_ in entry["parameters"])
    suffix=entry["type"].rsplit(")",1)[-1].strip()
    return "::".join(scopes+[entry["name"]])+"("+args+")"+shape(suffix)


def match(source,node,reason,records):
    body=node.child_by_field_name("body")
    start=node.start_byte
    hits=[]
    excluded=[]
    for witness in records:
        if witness["errors"]:
            continue
        for d in witness["definitions"]:
            if d["start"]==start or body and d["body"]==body.start_byte:
                if source[d["body"]:d["body"]+1]!=b"{" or source[d["close"]:d["close"]+1]!=b"}":
                    raise ValueError("macro or synthetic braces")
                if not start<=d["body"]<node.end_byte:
                    raise ValueError("Clang and parser body ranges disagree")
                hits.append((witness["platform"],d))
        for lo,hi,kind,name in witness["other"]:
            if (kind=="CXX_CATCH_STMT" and lo<=start<hi and node.end_byte==hi or
                kind in ("VAR_DECL","FIELD_DECL","FUNCTION_DECL") and lo==start or
                kind=="VAR_DECL" and lo<start and hi==node.end_byte+1 and
                source[node.end_byte:hi]==b"}" and source[lo:start].rstrip().endswith(b"{") or
                kind=="VAR_DECL" and body and lo<=body.start_byte<hi and start<lo and
                source[start:lo].lstrip().startswith(b"struct ")):
                excluded.append((kind,name))
    if not hits:
        if not excluded:
            raise ValueError("no positive AST witness")
        return dict(status="not-function",reason=reason,clangKind=excluded[0][0],name=excluded[0][1])
    active=[(p,d) for p,d in hits if p!="conditional"]
    hits=active or hits
    samples=[d for _,d in hits]
    if len({(d["kind"],d["name"],shape(d["result"])) for d in samples})!=1:
        raise ValueError("incompatible semantic return or name")
    entry=samples[0]
    versions=sorted({signature(d,source,node) for d in samples})
    # Conditional parameter lists can share one body. Publish the common
    # prefix of transformable arguments and retain all shapes in the ID.
    params=[]
    for choices in zip(*(d["parameters"] for d in samples)):
        if len({tuple(c) for c in choices})!=1:
            break
        name,ty,pos=choices[0]
        params.append([name,shape(ty),pos])
    return dict(status="definition",reason=reason,name=entry["name"],line=entry["line"],
                clangKind=entry["kind"],signature=" | ".join(versions),
                platforms=sorted({p for p,_ in active}),parameters=params,result=shape(entry["result"]),
                start=entry["start"],bodies=sorted({d["body"] for d in samples}),close=entry["close"])


def reconcile(paths,info):
    report={"format":1,"files":{},"unresolved":[],"diagnostics":[],"added":{}}
    counts=Counter()
    seen={}
    for path,old in sorted(paths.items()):
        src=(ROOT/path).read_bytes()
        records=info[path]
        for r in records:
            if r["errors"]:
                report["diagnostics"].append(dict(source=path,platform=r["platform"],errors=r["errors"]))
        omitted=[]
        _,original,_=weave(src,path,inspect_skip=lambda n,r:omitted.append((n,r)))
        if Counter(r for _,r in omitted)!=Counter(x["reason"] for x in old):
            raise ValueError(f"{path}: unsupported source drift; regenerate the primary audit")
        data=dict(source=path,sourceHash=hashlib.sha256(src).hexdigest(),bindings={},
                  evidence=[{k:r[k] for k in ("platform","tu","commandHash")} for r in records if not r["errors"]])
        for node,reason in omitted:
            try:
                binding=match(src,node,reason,records)
                data["bindings"][str(node.start_byte)]=binding
                if binding["status"]=="definition" and not binding["platforms"]:
                    counts["conditionalOnly"]+=1
                else:
                    counts[binding["status"]]+=1
            except ValueError as error:
                report["unresolved"].append(dict(source=path,line=node.start_point.row+1,reason=str(error)))
        mirror,rows,_=weave(src,path,semantic=data)
        if original!=[r for r in rows if r.get("semantic")!="clang-v1"]:
            raise ValueError(f"{path}: supplemental weaving modified a primary row")
        for row in rows:
            if row.get("semantic")!="clang-v1":
                continue
            site=(path,row["line"],row["signature"])
            if row["id"] in seen:
                raise ValueError(f"Ambiguous semantic ID: {seen[row['id']]} vs {site}")
            seen[row["id"]]=site
            if ("0x"+row["id"]+"ULL").encode() not in mirror:
                raise ValueError(f"{path}: missing ID in emitted C++")
            report["added"][row["id"]]=dict(source=path,line=row["line"],signature=row["signature"],
                args=[p["index"] for p in row["parameters"] if p["transform"]],
                replace=row["replace"],result=row["resultTransform"])
        report["files"][path]=data
    report["summary"]=dict(baseline=sum(map(len,paths.values())),files=len(paths),
        activeDefinitions=counts["definition"],conditionalOnly=counts["conditionalOnly"],
        notFunctions=counts["not-function"],unresolved=len(report["unresolved"]),diagnostics=len(report["diagnostics"]))
    return report
