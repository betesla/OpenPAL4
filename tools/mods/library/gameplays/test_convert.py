"""Offline checks: requires the same signed-source cache as convert.py."""
import argparse
import json
from pathlib import Path
import convert as c
import schema_v2
import upstream as u


def verify(stock,cache,out):
    source=json.loads((u.HERE/"sources.json").read_bytes())
    report=json.loads((out/"sources.json").read_bytes())
    schema=u.HERE.parents[3]/"game/core/mods/database_schema_v2.inc"
    u.check(schema_v2.generate(stock)==schema.read_text("utf8"),"schema drift")
    base=c.baseline(stock)
    files={p["id"]:p for p in source["entries"]}
    u.check(len(files)==22 and set(files)=={x["id"] for x in report["entries"]},"release set mismatch")
    for d in base.values():
        for name,t in d["tables"].items():
            c.columns[name]={f["name"]:i for i,f in enumerate(t["fields"])}
    totals=0
    for item in report["entries"]:
        mid=item["id"]
        root=out/item["project"]
        mod=json.loads((root/"mod.json").read_bytes())
        release=files[mid]
        for k in ("id","version","name","author"):
            u.check(mod[k]==release[k],mid+": "+k)
        u.check(set(mod["requires"]["capabilities"])=={"vk.rules.database@2","vk.save.branch@1"},"branch")
        u.check(set(files)-{mid}<=set(mod["conflicts"]),"suite coexistence")
        manifest,raw=u.obtain(cache,release,True)
        u.check(manifest["files"]==release["files"],"member hash drift")
        u.check(set(p.relative_to(root).as_posix() for p in root.glob("**/*") if p.is_file())==
                {"mod.json",*mod["resources"].values()},"unexpected asset")
        docs=[]
        for path in mod["resources"].values():
            data=(root/path).read_bytes()
            u.check(len(data)<=262144 and path.endswith(".json"),"patch budget")
            doc=json.loads(data)
            u.check(doc["schema"]==2,"wrong patch version")
            docs.append(doc)
        edits=[e for doc in docs for e in doc["edits"]]
        u.check(u.sha(c.dump(edits))==item["sha256Edits"],"converted artifact drift")
        totals+=len(edits)
        wanted={}
        audit={"overrides":[],"identicalDuplicates":0,"truncated":[],"rekeyed":[]}
        documents={member:c.parse(raw[member]) for member in u.FILES}
        if item.get("unusedReservations"):
            props=documents["Pal4db.db"]["tables"]["Property"]
            blank=next(r for r in props["rows"] if r[0]==item["unusedReservations"][0])
            level=next(i for i,f in enumerate(props["fields"]) if f["name"]=="PRIZE_LEVEL")
            for row,index,value in [(blank,level,1),(documents["shopdb.db"]["tables"]["Good"]["rows"][0],2,blank[0])]:
                old=row[index]
                row[index]=value
                try:
                    c.omit_reserved(documents,{})
                except ValueError:pass
                else:raise ValueError("active or referenced blank item was omitted")
                finally:row[index]=old
        c.omit_reserved(documents,audit)
        for member,current in documents.items():
            for name,t in current["tables"].items():
                if base[member]["tables"][name]["rows"]==t["rows"]:continue
                wanted[name]=[r[0] for r in t["rows"]] if name=="DropProperty" else c.normalized(name,t,audit)
        c.replay(docs,wanted)
        u.check(all(item[k]==v for k,v in audit.items()),"normalization not accounted for")
        u.check(set(item["tables"])==set(wanted),mid+" missing table")
        for row in wanted.get("AiProperty",{}).values():
            u.check(row[2]<8 and row[3]<4 and sum(row[4:9]+row[10:13])<=1.001 and sum(row[14:17])<=1.001,
                    mid+" invalid native AI weights")
    print(len(files),"signed release projections verified;",totals,"operations")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("stock","cache","out"):p.add_argument("--"+k,type=Path,required=True)
    verify(**vars(p.parse_args()))
