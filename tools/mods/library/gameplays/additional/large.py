"""Large, isolated branch data with ordered FX/skill references and module text sources."""
from pathlib import Path
import json
import collections
import re
from projects import check,sha,extra,c,ef,archive,origin,sign,parser,SUITES
from source_modules import materialize,RELEASE
from assets import HERE,details,eligible,stock_hash

BULK=dict(edits=32768,bytes=6<<20,skillRows=24576,cloneBytes=32<<20)
OPTIONAL={"AiProperty","AiConfig","Skill","Magic","Stunt","Good"}


def shop(t):
    rows=[]
    for key,*tail in t["rows"]:
        check(re.fullmatch("shop[0-9]{3}",key) and key!="shop000","unsupported shop key")
        rows.append([int(key[4:]),*tail])
    return dict(t,rows=rows)


def refs(docs):
    tables={k:v for doc in docs.values() for k,v in doc["tables"].items()}
    ids={key:{r[0] for r in t["rows"]} for key,t in tables.items()}
    counts=collections.Counter()
    for name,t in tables.items():
        for i,col in enumerate(t["fields"]):
            key=col["name"]
            if key=="SHOP_ID" and name=="Good":target=["ShopProperty"]
            elif key in ("ATTACHED_SKILL","PA_ATTACHED_SKILL","EA_SKILL_ID","PRA_SKILL_ID"):target=["Skill"]
            elif key=="PARENT_MAGIC":target=["Magic"]
            elif key=="AI_TYPE" and name!="AiConfig":target=["AiConfig"]
            elif key.startswith("MONSTER_MAGIC_"):target=["Magic","Stunt"]
            elif key in ("CA_LOSABLE_PROPERTY","PRA_PRODUCT_ID") or re.fullmatch("MDT_[0-9]+_ID",key):target=["Property","Equip"]
            else:continue
            valid=set().union(*(ids[n] for n in target))
            for row in t["rows"]:
                val=row[i]
                if val in (0,4294967295,""):continue
                check(val in valid,f"missing reference {name}.{row[0]}.{key}={val}")
                counts[name+"."+key]+=1
    return dict(counts)


def project_database(base,raw,report,mod,root):
    docs={k:c.parse(v) for k,v in raw.items()}
    report["references"]=refs(docs)
    c.omit_reserved(docs,report)
    edits=[]
    wanted={}
    report.update(tables={},truncated=[],overrides=[],rekeyed=[],identicalDuplicates=0,paddingBytes={},editorMetadata=[])
    for member in c.FILES:
        before=base[member]
        now=docs[member]
        check(now["tables"].keys()==before["tables"].keys(),"table drift")
        changed=[k for k,v in now["properties"].items() if before["properties"].get(k)!=v]
        check(set(changed)<={"AiType","EquipType"},"changed field annotations")
        report["editorMetadata"]+=changed
        report["paddingBytes"][member]=len(raw[member])-now["bytes_consumed"]
        for name,t in now["tables"].items():
            prior=before["tables"][name]
            check([(f["name"],f["type"]) for f in prior["fields"]]==[(f["name"],f["type"]) for f in t["fields"]],"schema drift")
            if prior["rows"]==t["rows"]:continue
            check(member!="combatDb.db","unsupported combat translation edits")
            if name=="ShopProperty":
                t=shop(t)
                source={r[0]:r for r in shop(prior)["rows"]}
                check(set(source)==set(range(1,40)),"unexpected stock shops")
                c.templates[name]=source,{}
            source=c.templates[name][0]
            current=c.normalized(name,t,report)
            wanted[name]=current
            fields=[f["name"] for f in t["fields"]]
            sequence=list(source)
            writes=0
            for key,row in current.items():
                edit=dict(table=name,id=key)
                if key in source:
                    old=source[key]
                else:
                    template=min(source) if name=="ShopProperty" else c.nearest(name,tuple(row[1:]))
                    edit.update(clone=template,name=name.lower()+"_"+str(key))
                    old=source[template]
                    sequence.append(key)
                changes={col:c.delta(u,v) for col,u,v in zip(fields[1:],old[1:],row[1:]) if u!=v}
                if changes or key not in source:
                    edits.append(dict(edit,set=changes))
                    writes+=len(changes)
            if sequence!=list(current):
                check(name in OPTIONAL,"unsupported deletion/order: "+name)
                edits.append(dict(table=name,layout=list(current)))
            report["tables"][name]=dict(fields=writes,added=len(current.keys()-source.keys()),
                                       removed=sorted(source.keys()-current.keys()),rows=len(current))
            if name=="Monster":report["monster2501"]={k:current[2501][fields.index(k)] for k in ("CA_MAX_HP","CA_EXPERIENCE")}
    size=0
    docs=[]
    for i,part in enumerate(c.split(edits)):
        doc=dict(part,bulk=True)
        file=f"content/db{i:03d}.json"
        mod["resources"][f"rules/database/{mod['id']}/{i:03d}"]=file
        body=c.dump(doc)
        check(len(body)<=262144,"oversized fragment")
        (root/file).write_bytes(body)
        size+=len(body)
        docs.append(json.loads((root/file).read_bytes()))
    check(24576<len(edits)<=BULK["edits"] and size<=BULK["bytes"],"bulk budget")
    check(len(wanted["Skill"])<=BULK["skillRows"],"skill capacity")
    c.replay(docs,wanted)
    report.update(edits=len(edits),bytes=size,sha256Edits=sha(c.dump(edits)),budget=BULK)


def referenced(args,files,index):
    refs=collections.defaultdict(set)
    exact=collections.defaultdict(list)
    for item in files:
        group,key=details(item)
        if group!="effect" or not eligible(item):continue
        if "/" in key:exact[(Path(key).name,item["sha256"])].append(key)
        if not key.endswith(".eft"):continue
        file=args.workspace/"cache"/item["sha256"]
        if not file.exists():continue
        raw=ef.checked(item,file.read_bytes()).lower()
        for match in re.finditer(rb"attr_[a-z0-9_]+texture(.{4})",raw,re.S):
            size=int.from_bytes(match[1],"little")
            if not 0<size<=100:continue
            encoded=raw[match.end():match.end()+size]
            if not re.fullmatch(rb"[a-z0-9_./\\-]+",encoded):continue
            name=encoded.decode("ascii").replace("\\","/")
            if "." in name:refs[Path(name).stem].add("tex/"+name.rsplit(".",1)[0]+".dds")
    for rec in files:
        if not eligible(rec):continue
        group,path=details(rec)
        if group=="effect" and "/" not in path:
            same=exact[path,rec["sha256"]]
            prior=[k for k in index[path] if stock_hash(args,group,k)==rec["sha256"]]
            candidates=refs[Path(path).stem]
            if len(same)==1:path=same[0]
            elif len(prior)==1:path=prior[0]
            elif len(index[path])==1:path=index[path][0]
            elif path.endswith(".eft"):path="script/"+path
            else:
                check(len(candidates)==1,"ambiguous original texture "+path)
                path=next(iter(candidates))
        yield rec,group,path


def build(args):
    check(not args.out.resolve().is_relative_to(HERE.parents[3]),"private output only")
    args.out.mkdir(parents=True,exist_ok=False)
    owner=RELEASE["id"]
    meta,m,raw,payload=origin(args,owner)
    mod={k:meta[k] for k in ("name","id","version","author")}
    mod.update(format=1,role="extension",hostApi="^1.0.0",resources={},
               conflicts=sorted((SUITES|set(m.get("conflicts",[])))-{owner}),
               requires=dict(capabilities=["vk.rules.database@2","vk.rules.bulk@1","vk.story.module@1",
                                            "vk.resource.overlay@1","vk.save.branch@1"]))
    root=args.out/"projects"/owner
    (root/"content").mkdir(parents=True)
    report=dict(meta,project="projects/"+owner,description=m["description"])
    project_database(extra.baselines(args.db),raw,report,mod,root)
    print("database",report["edits"],report["bytes"],report["monster2501"],flush=True)
    report["scripts"]=materialize(args.cache,root/"content/modules")
    for module in report["scripts"]:
        mod["resources"]["vfs/script-source/"+module+".as"]="content/modules/"+module+".as"
    store=args.out/"store";store.mkdir()
    keys,blobs,origin_data=archive(args,payload,store,referenced)
    members={}
    for i,(digest,(kind,data)) in enumerate(blobs.items()):
        file=f"content/a{i:04d}."+("json" if kind=="stream" else "bin")
        (root/file).write_bytes(data)
        members[digest]=file
    for key,digest in keys.items():
        mod["resources"][blobs[digest][0]+"/"+key]=members[digest]
    report.update(assetSource={k:v for k,v in origin_data.items() if k not in ("assets","excluded")},
                  assets=origin_data["assets"],excluded=origin_data["excluded"])
    c.save(root/"mod.json",mod)
    c.save(args.out/"sources.json",dict(entries=[report]))
    if args.key:
        public,report["vkDigest"]=sign(args,root,owner)
        c.save(args.out/"trust.json",{owner:public})
        c.save(args.out/"sources.json",dict(entries=[report]))
    print("modules",len(report["scripts"]),"assets",len(report["assets"]))


if __name__=="__main__":
    build(parser().parse_args())
