"""Build and sign the gameplay projects from authenticated, already staged objects."""
import argparse
from collections import defaultdict
from functools import lru_cache
import json
import os
from pathlib import Path
import re
import subprocess
import sys

import assets as a
from assets import check,sha,ef,HERE,RELEASES
import sfx
import extra
import convert as c
import upstream as u

PURE={r["id"]:r for r in json.loads((HERE/"sources.json").read_bytes())["entries"]}
IDS=("dbqw.pal4_v28","dbqw.ymlx_v27","dbqw.ymlx_v27o","dbqw.ymlx_v27s","dbqw.murong_mg_v27","dbqw.mg_v27")
SUITES=set(PURE)|{r["id"] for r in ef.RELEASES if r["kind"] in {"assets","inherits","archive"}}
INHERITED="dbqw.ymlx_v27"


def database(mod,report,base,raw,root):
    # Only the reference *check* gets this view. UpgradeData.CA_MAX_HP is
    # a scalar health value, not a Property foreign key. No data is rewritten.
    guard=c.omit_reserved
    def typed(docs,audit):
        original=docs["Pal4db.db"]["tables"]
        upgrade=original["UpgradeData"]
        hp=next(i for i,f in enumerate(upgrade["fields"]) if f["name"]=="CA_MAX_HP")
        view=dict(upgrade,rows=[row[:hp]+row[hp+1:] for row in upgrade["rows"]])
        filtered=dict(docs)
        filtered["Pal4db.db"]=dict(docs["Pal4db.db"],tables=dict(original,UpgradeData=view))
        guard(filtered,audit)
        # Empty, new monster allocation rows are not combatants. Only drop a row
        # with no payload whatsoever, and never accept a typed reference to it.
        table=original["Monster"]
        stock=c.templates["Monster"][0]
        holes={r[0] for r in table["rows"] if r[0] and r[0] not in stock and not any(r[1:])}
        if holes:
            check(len(holes)==sum(r[0] in holes for r in table["rows"]),"duplicate monster reservation")
            unrelated={("Good","GOODS_ID"),("Property","ID"),("UpgradeData","CA_MAX_HP"),
                       ("Monster","CA_LOSABLE_PROPERTY"),*(("Monster",f"MDT_{i}_ID") for i in range(1,5))}
            for doc in docs.values():
                for name,t in doc["tables"].items():
                    for row in t["rows"]:
                        for field,value in zip(t["fields"],row):
                            if name=="Monster" and field["name"]=="MONSTER_ID":continue
                            if value in holes:check((name,field["name"]) in unrelated,"reserved monster is referenced")
            table["rows"]=[r for r in table["rows"] if r[0] not in holes]
            audit["emptyMonsterReservations"]=sorted(holes)
    try:
        c.omit_reserved=typed
        extra.database(mod,report,base,raw,root)
    finally:c.omit_reserved=guard


def origin(args,owner):
    if owner in PURE:
        meta=dict(PURE[owner],public_key=u.KEY)
        m,raw=u.obtain(args.pure_cache,meta,True)
        check(m["files"]==meta["files"],"database-only inventory drift")
    else:
        meta=RELEASES[owner]
        if meta["kind"]=="inherits":m,data=ef.archive(args.cache,meta,True)
        else:
            m=ef.tagged_manifest(args.cache,meta,True)
            data={r["path"]:ef.tagged_source(args.cache,meta,r,True) for r in m["files"]
                  if r["path"].lower().startswith("gamedata/database/")}
        raw={next(k for k in c.FILES if name.lower()=="gamedata/database/"+k.lower()):b for name,b in data.items()}
    check(set(raw)==set(c.FILES),"incomplete database")
    check(all(meta[k]==m[k] for k in ("name","version","id")) and meta["signedAuthor"]==m["author"],
          "source identity drift: "+owner)
    if owner in ("dbqw.murong_mg_v27","dbqw.mg_v27"):
        row=next(x for x in json.loads(args.inherited.read_bytes())["entries"] if x["id"]==owner)
        provider=RELEASES[INHERITED]
        check(row["base"]==INHERITED and provider["version"]==row["min_version"] and
              provider["public_key"]==row["base_public_key"] and all(meta[k]==row[k] for k in
              ("id","version","name","public_key","size","author")),"untrusted asset inheritance")
        meta=dict(meta,inheritance=row)
        payload=provider
    else:payload=meta
    return meta,m,raw,payload


def logical(key):
    if key.isascii():
        check(re.fullmatch("[a-z0-9_./-]+",key) and all(k not in ("",".","..") for k in key.split("/")),"bad key "+key)
        return [key]
    # Manifest format 1 is ASCII. A separate optional engine patch handles
    # narrow, byte-exact original names. No path is decoded to an OS filename.
    result=[]
    for encoding in ("utf8","gbk"):
        raw=key.encode(encoding)
        check(len(raw)<=50 and b"\\" not in raw,"unrepresentable legacy path")
        code="legacy-bytes/"+raw.lower().hex()
        if code not in result:result.append(code)
    return result


def mapped(args,files,index):
    paths={r["path"].lower():r for r in files}
    for rec in files:
        grp,path=a.details(rec)
        if not a.eligible(rec):continue
        actual=path
        if grp=="effect" and "/" not in path:
            matches=index[path]
            if len(matches)==1:
                proposed=matches[0]
                if ("gamedata/effect/"+proposed) not in paths:actual=proposed
            elif len(matches)>1:
                stem,ext=rec["path"].lower().rsplit(".",1)
                ref=paths.get(stem+"原版."+ext)
                matched=[k for k in matches if ref and a.stock_hash(args,grp,k)==ref["sha256"]]
                check(len(matched)==1,"ambiguous effect "+path)
                actual=matched[0]
            elif path.endswith(".png") and len(index[path[:-4]+".dds"])==1:
                actual=index[path[:-4]+".dds"][0][:-4]+".png"
        if grp=="palweapon" and "/" not in path:
            candidate=Path(path).stem+"/"+path
            if a.stock_hash(args,grp,candidate) is not None:actual=candidate
        if grp=="effect" and path.startswith("xlz/"):actual="tex/"+path
        yield rec,grp,actual


def archive(args,release,store,mapper=mapped):
    m=ef.tagged_manifest(args.cache,release,True)
    sounds,refs=sfx.evidence(args,release)
    if sounds and release["id"]!=INHERITED:
        related,proven=sfx.evidence(args,RELEASES[INHERITED])
        for name,evidence in proven.items():
            if name in sounds and sounds[name]["sha256"]==related[name]["sha256"]:
                refs.setdefault(name,[INHERITED,*evidence])
    by_key={}
    omitted={}
    clips=defaultdict(set)
    animation_additions=defaultdict(set)
    audit=[]
    payloads={}
    def add(key,raw,src):
        digest=sha(raw)
        if key in by_key:check(by_key[key]==digest,"mount collision "+key+" from "+src)
        by_key[key]=digest
        if digest not in payloads:
            payloads[digest]=("stream",extra.put(store,raw)) if len(raw)>65536 else ("vfs",raw)
    for rec in m["files"]:
        name=rec["path"]
        if name.lower().startswith("gamedata/editdata/script/"):
            omitted[name]="separate text module" if name.lower().endswith((".cs","worldmap.csb")) else "non-source index or excluded music"
        elif not a.eligible(rec) and not sfx.approved(rec) and not name.lower().startswith("gamedata/database/"):
            omitted[name]="author reference/backup or editor-only member"
    for rec,group,key in mapper(args,m["files"],extra.effect_index(args.stock)):
        name=rec["path"]
        stock=a.stock_hash(args,group,key)
        if stock==rec["sha256"]:
            omitted[name]="unchanged stock"
            continue
        data=ef.checked(rec,(args.workspace/"cache"/rec["sha256"]).read_bytes())
        if group=="palactor" and key.endswith(".anm"):
            model,animation=key.split("/")
            if not a.stock_hash(args,group,model+"/"+model+".dff"):
                clips[model].add(animation[:-4])
            elif not stock:animation_additions[model].add(animation[:-4])
        keys=logical(key)
        for k in keys:add(k,data,name)
        audit.append(dict(source=name,keys=keys,stock=stock,sha256=rec["sha256"],size=len(data)))
    for key,rec in sounds.items():
        name=rec["path"]
        if key not in refs:
            omitted[name]="no confirmed SFX reference; not fetched"
            continue
        data=ef.checked(rec,(args.workspace/"cache"/rec["sha256"]).read_bytes())
        add(key,data,name)
        audit.append(dict(source=name,keys=[key],sha256=rec["sha256"],size=len(data),evidence=refs[key]))
    for group,index in (("animations.lst",clips),("animations-extra.lst",animation_additions)):
        for model,names in index.items():
            check(1<=len(names)<=128 and all(re.fullmatch("[a-z0-9_-]+",x) for x in names),"invalid animations")
            add(model+"/"+group,("\n".join(sorted(names))+"\n").encode(),"animation catalogue")
    check(len(m["files"])==len(audit)+len(omitted)+3,"unaccounted source members")
    return by_key,payloads,dict(id=release["id"],version=release["version"],author=m["author"],
        manifestSha256=release["manifestSha256"],public_key=m["public_key"],assets=audit,excluded=omitted)


def sign(args,root,owner):
    folder=args.out/"library";folder.mkdir(exist_ok=True)
    dest=folder/(owner+".p4mod")
    cmd=[sys.executable,"-B",str(HERE.parents[1]/"build.py"),str(root),str(dest),"--host",str(args.host),"--key",str(args.key)]
    run=subprocess.run(cmd,capture_output=True,env=dict(os.environ,TEMP=str(args.workspace),TMP=str(args.workspace)))
    response=json.loads(run.stdout if run.returncode==0 else run.stderr)
    check(run.returncode==0 and response["ok"],str(response.get("error"))[:360])
    return response["data"]["publicKey"],response["data"]["digest"]


def build(args):
    check(not args.out.resolve().is_relative_to(HERE.parents[3]),"private output only")
    args.out.mkdir(parents=True,exist_ok=False)
    store=args.out/"store";store.mkdir()
    base=extra.baselines(args.db)
    reports=[];trust={}
    @lru_cache(maxsize=2)
    def shared(provider):
        return archive(args,RELEASES[provider],store)
    for owner in args.ids:
        print("preparing",owner,flush=True)
        meta,m,raw,payload=origin(args,owner)
        mod={k:meta[k] for k in ("id","name","author","version")}
        mod.update(format=1,role="extension",hostApi="^1.0.0",requires=dict(capabilities=["vk.resource.overlay@1"]),
                   conflicts=sorted((SUITES|set(m.get("conflicts",[])))-{owner}),resources={})
        project=args.out/"projects"/owner
        (project/"content").mkdir(parents=True)
        report=dict(meta,project="projects/"+owner,description=m["description"])
        database(mod,report,base,raw,project)
        keys,blobs,record=shared(payload["id"])
        paths={}
        for index,(digest,(kind,blob)) in enumerate(blobs.items()):
            member=f"content/a{index:04d}."+("json" if kind=="stream" else "bin")
            (project/member).write_bytes(blob)
            paths[digest]=member
        for key,digest in keys.items():mod["resources"][blobs[digest][0]+"/"+key]=paths[digest]
        report.update(assetSource={k:v for k,v in record.items() if k not in ("assets","excluded")},
                      assets=record["assets"],excluded=record["excluded"])
        c.save(project/"mod.json",mod)
        if args.key:
            trust[owner],report["vkDigest"]=sign(args,project,owner)
            c.save(args.out/"trust.json",trust)
        reports.append(report)
        c.save(args.out/"sources.json",dict(entries=reports))
        print(owner,report["edits"],len(record["assets"]),len(mod["resources"]),report["monster2501"],flush=True)


def parser():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("cache","pure-cache","inherited","workspace","stock","db","out","host","key"):
        p.add_argument("--"+name,type=Path,required=name not in ("host","key"))
    p.add_argument("--ids",nargs="+",choices=IDS,default=list(IDS))
    return p


if __name__=="__main__":
    args=parser().parse_args()
    check(bool(args.key)==bool(args.host),"provide both signing identity and verifier")
    build(args)
