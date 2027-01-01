"""Translate signed PAL4Mods database-only releases to VK incremental authoring projects."""
import argparse
import collections
import copy
import functools
import importlib.util
import json
from pathlib import Path
from upstream import HERE, FILES, KEY, check, sha, obtain


def dump(obj):
    return json.dumps(obj,ensure_ascii=False,allow_nan=False,separators=(",",":")).encode()


def save(path,obj):
    path.write_text(json.dumps(obj,indent=2,ensure_ascii=False,allow_nan=False)+"\n","utf8")


# Use the same framing as the stock reader, in an isolated module with a
# lossless byte reader: padding bytes and truncated records require an audit.
spec=importlib.util.spec_from_file_location("legacy_db",HERE.parents[2]/"portable/game_database_reader.py")
reader=importlib.util.module_from_spec(spec)
spec.loader.exec_module(reader)


class LegacyReader(reader.Reader):
    def text(self):
        raw=self.take(self.count(1024*1024)).split(b"\0",1)[0]
        # CP936 A3A0 = private-use blank rendered in these menus as padding.
        return raw.replace(b"\xa3\xa0",b"\xa1\xa1").decode("gbk","surrogateescape")


reader.Reader=LegacyReader


def parse(blob):
    limit=blob.rfind((20060226).to_bytes(4,"little"))+4
    check(limit>4 and not any(blob[limit:]),"non-padding trailer")
    return reader.read_database(blob[:limit])


def omit_reserved(documents,report):
    """Omit only inert, newly allocated, unreferenced slots in a Property array."""
    items=documents["Pal4db.db"]["tables"]["Property"]
    names=[f["name"] for f in items["fields"]]
    excluded=set()
    for row in items["rows"]:
        record=dict(zip(names,row))
        if record["PA_NAME"]:continue
        # A blank display name alone is not a reservation. Demand a dormant
        # item with no price, reward, effects, skills, actor flags or actions.
        allowed={"ID","PA_DESCRIPTION","PA_MODEL","PA_TEXTURE","TARGET","TYPE"}
        dormant=record["TYPE"]==1 and record["TARGET"]==2 and all(not v for k,v in record.items() if k not in allowed)
        check(row[0] not in templates["Property"][0] and (dormant or not any(row[1:])),"active item has no name")
        check(row[0] not in excluded,"duplicate reservation")
        excluded.add(row[0])
    report["unusedReservations"]=sorted(excluded)
    if not excluded:return
    for doc in documents.values():
        for name,t in doc["tables"].items():
            for row in t["rows"]:
                for v in row[1:] if name=="Property" else row:
                    check(v not in excluded and not(isinstance(v,str) and any(str(i) in v for i in excluded)),
                          "referenced reservation: "+name)
    kept=[row for row in items["rows"] if row[0] not in excluded]
    level=names.index("PRIZE_LEVEL")
    for rank in range(1,7):
        def pool(rows):return [r[0] for r in rows if r[level]==rank]
        check(pool(items["rows"])==pool(kept),"reward pool changed")
    items["rows"]=kept


def normalized(table,t,report):
    fields=[f["name"] for f in t["fields"]]
    rows={}
    # AI looks up (AI_TYPE, TEAM_STATE, ENEMY_STATE); its repeated row
    # numbers are not identities. Good similarly enumerates shop offers.
    occupied={r[0] for r in t["rows"]}
    if table in ("AiProperty","Good"):occupied.update(templates[table][0])
    spare=max(occupied,default=0)+1
    for index,raw in enumerate(t["rows"]):
        row=raw.copy()
        key=row[0]
        if table in ("Skill","Monster") and key==0:
            check(not any(row),"nonempty zero-ID combat record")
            padding=report.setdefault("zeroRows",{})
            padding[table]=padding.get(table,0)+1
            continue
        if key in rows and table in ("AiProperty","Good"):
            report["rekeyed"].append([table,index,key,spare])
            row[0]=key=spare
            spare+=1
        for i,v in enumerate(row):
            if isinstance(v,str) and any(0xdc80<=ord(c)<=0xdcff for c in v):
                check(table=="Introduction" and key==10 and v.endswith("\udcc1\x1c"),"unknown truncated text")
                row[i]=v[:-2]
                report["truncated"].append([table,key,fields[i],"c11c"])
        if key in rows:
            # Non-index identifiers are actual references. Match AddOrReplace.
            if rows[key]!=row:
                check((table=="Skill" and key in (4396,22295,23157,23158,30779)) or (table,key) in {
                    ("Skill",20815),("Skill",20819),("Skill",20820),("Skill",20821),("Skill",20825),("Skill",22950),
                    ("Skill",17047),("Skill",17174),("Stunt",4369)},"unknown duplicate")
                report["overrides"].append([table,key])
            else:report["identicalDuplicates"]+=1
        rows[key]=row
    return rows


def delta(old,value):
    if isinstance(value,str):
        i=0
        while i<len(old) and i<len(value) and old[i]==value[i]:i+=1
        if i and (i>=10 or value==old[:i]):
            return dict(prefixBytes=len(value[:i].encode()),append=value[i:])
    return value


@functools.lru_cache(maxsize=30000)
def nearest(name,values):
    # A per-column inverted index finds similar pristine rows without a
    # quadratic scan of all field values for every new Skill or AiProperty.
    source,index=templates[name]
    scores=dict.fromkeys(source,0)
    for i,v in enumerate(values):
        weight=1+(len(v.encode()) if isinstance(v,str) else 0)
        for key in index[i].get(v,()):
            scores[key]+=weight
    return max(source,key=scores.__getitem__)


templates={}


def baseline(stock):
    docs={}
    nearest.cache_clear()
    templates.clear()
    for name in FILES:
        blob=(stock/name).read_bytes()
        docs[name]=parse(blob)
        for table,t in docs[name]["tables"].items():
            source={row[0]:row for row in t["rows"]}
            index=[collections.defaultdict(list) for f in t["fields"][1:]]
            for key,row in source.items():
                for col,v in zip(index,row[1:]):col[v].append(key)
            templates[table]=source,index
    return docs


def compare(original,raw,report):
    edits=[]
    wanted={}
    documents={member:parse(raw[member]) for member in FILES}
    omit_reserved(documents,report)
    for member in FILES:
        a=original[member]
        b=documents[member]
        report["paddingBytes"][member]=len(raw[member])-b["bytes_consumed"]
        check(a["tables"].keys()==b["tables"].keys(),"table drift")
        changed=[k for k,v in b["properties"].items() if a["properties"].get(k)!=v]
        check(set(changed)<= {"AiType","EquipType"},"unknown changed properties")
        report["editorMetadata"]+=changed
        for name,t in b["tables"].items():
            before=a["tables"][name]
            check([(f["name"],f["type"]) for f in before["fields"]]==[(f["name"],f["type"]) for f in t["fields"]],
                  "column drift "+name)
            if t["rows"]==before["rows"]:continue
            if name=="DropProperty":
                layout=[row[0] for row in t["rows"]]
                edits.append(dict(table=name,layout=layout))
                report["tables"][name]=dict(rows=len(layout),fields=len(layout),added=0,removed=[])
                wanted[name]=layout
                continue
            check(member!="combatDb.db","unexpected changed combat translations")
            keys=[f["name"] for f in t["fields"]]
            current=normalized(name,t,report)
            source=templates[name][0]
            if name=="Monster" and list(current)[:len(source)]!=list(source) and source.keys()<=current.keys():
                # ReadOriginalCombatData consumes a std::map keyed by MONSTER_ID.
                # Unlike the shop/AI arrays there is no iteration contract for
                # the incoming file's row position; keep the original key slots.
                report["monsterSourceOrder"] = list(current)
                current={k:current[k] for k in source}|{k:r for k,r in current.items() if k not in source}
            wanted[name]=current
            order=list(source)
            changes=0
            for key,row in current.items():
                e=dict(table=name,id=key)
                if key in source:
                    base=source[key]
                else:
                    template=nearest(name,tuple(row[1:]))
                    base=source[template]
                    e.update(clone=template,name=name.lower()+"_"+str(key))
                    order.append(key)
                fields={k:delta(u,v) for k,u,v in zip(keys[1:],base[1:],row[1:]) if u!=v}
                if fields or key not in source:
                    edits.append(dict(e,set=fields))
                    changes+=len(fields)
            if list(current)!=order:
                check(name in ("AiConfig","AiProperty","Stunt","Good","Skill"),"unhandled order: "+name)
                edits.append(dict(table=name,layout=list(current)))
            report["tables"][name]=dict(fields=changes,added=len(current.keys()-source.keys()),
                removed=sorted(source.keys()-current.keys()),rows=len(current))
            if name=="Monster":
                report["monster2501"]={k:current[2501][keys.index(k)] for k in ("CA_MAX_HP","CA_EXPERIENCE")}
    return edits,wanted


def replay(parts,wanted):
    result={name:copy.deepcopy(templates[name][0]) for name in wanted}
    layouts={}
    for doc in parts:
        for edit in doc["edits"]:
            name=edit["table"]
            if "layout" in edit:
                layouts[name]=edit["layout"]
                continue
            table=result[name]
            key=edit["id"]
            if "clone" in edit:
                check(key not in table,"duplicate clone")
                table[key]=templates[name][0][edit["clone"]].copy()
                table[key][0]=key
            row=table[key]
            for field,v in edit["set"].items():
                i=columns[name][field]
                if isinstance(v,dict):
                    v=row[i].encode()[:v["prefixBytes"]].decode()+v["append"]
                row[i]=v
    for name,ids in layouts.items():
        if name=="DropProperty":
            check(ids==wanted[name],"ordered drop mismatch")
            continue
        result[name]={key:result[name][key] for key in ids}
    for name,rows in wanted.items():
        if name=="DropProperty":continue
        check(list(result[name].values())==list(rows.values()),"replay mismatch: "+name)


columns={}


def split(edits):
    doc=dict(schema=2,edits=[])
    size=0
    for edit in edits:
        n=len(dump(edit))+1
        if size+n>250000:
            check(doc["edits"],"oversize row")
            yield doc
            doc=dict(schema=2,edits=[])
            size=0
        doc["edits"].append(edit)
        size+=n
    if size:yield doc


def generate(args):
    lock=json.loads((HERE/"sources.json").read_bytes())
    check(lock["publicKey"]==KEY,"pinned signer changed")
    baseline_hash=json.loads((HERE/"stock.json").read_bytes())
    check({n:sha((args.stock/n).read_bytes()) for n in FILES}==baseline_hash,"wrong original database members")
    base=baseline(args.stock)
    for d in base.values():
        for name,t in d["tables"].items():columns[name]={f["name"]:i for i,f in enumerate(t["fields"])}
    out=args.out.resolve()
    check(not out.is_relative_to(HERE.parents[3]),"use a private output folder outside the source tree")
    out.mkdir(parents=True,exist_ok=False)
    reports=[]
    for release in lock["entries"]:
        mid=release["id"]
        manifest,raw=obtain(args.cache,release,args.offline)
        check(manifest["files"]==release["files"],"pinned member drift")
        report=dict(release,tables={},truncated=[],overrides=[],rekeyed=[],identicalDuplicates=0,paddingBytes={},editorMetadata=[])
        edits,wanted=compare(base,raw,report)
        docs=list(split(edits))
        size=sum(len(dump(d)) for d in docs)
        check(0<len(edits)<=24576 and size<=6291456,"patch budget "+mid+" "+str((len(edits),size)))
        root=out/"projects"/mid
        (root/"content").mkdir(parents=True)
        mod={k:release[k] for k in ("id","author","name","version")}
        conflicts=set(manifest.get("conflicts",[])) | {p["id"] for p in lock["entries"]}
        mod.update(format=1,role="extension",hostApi="^1.0.0",
            requires=dict(capabilities=["vk.rules.database@2","vk.save.branch@1"]),
            conflicts=sorted(conflicts-{mid}),resources={})
        for i,doc in enumerate(docs):
            path=f"content/{i:03d}.json"
            mod["resources"][f"rules/database/{mid}/{i:03d}"]=path
            (root/path).write_bytes(dump(doc))
        save(root/"mod.json",mod)
        replay([json.loads((root/path).read_bytes()) for path in mod["resources"].values()],wanted)
        report.update(edits=len(edits),bytes=size,description=manifest["description"],
                      project="projects/"+mid,sha256Edits=sha(dump(edits)))
        reports.append(report)
        print(mid,len(edits),size,report["monster2501"],flush=True)
    save(out/"sources.json",dict(publicKey=KEY,entries=reports))


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ("stock","cache","out"):parser.add_argument("--"+arg,type=Path,required=True)
    parser.add_argument("--offline",action="store_true")
    generate(parser.parse_args())
