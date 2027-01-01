"""Build the verified small mixed releases and standalone effect library (external chunks)."""
import argparse
import collections
import json
from pathlib import Path
import re
import convert as c
from extra_fetch import RELEASES,archive
from upstream import sha,check,HERE,FILES

BIG=4<<20
SMALL=256<<10


def baselines(db):
    check({n:sha((db/n).read_bytes()) for n in FILES}==json.loads((HERE/"stock.json").read_bytes()),
          "wrong original database members")
    docs=c.baseline(db)
    for d in docs.values():
        for name,t in d["tables"].items():
            c.columns[name]={f["name"]:i for i,f in enumerate(t["fields"])}
    return docs


def effect_index(stock):
    names=collections.defaultdict(list)
    for line in (stock/"Effect/.pal4_cpk_meta/entries.tsv").read_bytes().splitlines()[1:]:
        member=line.split(b"\t")[1].decode("ascii","replace").replace("\\","/").lower()
        names[member.split("/")[-1]].append(member)
    return names


def member(path,stock,index):
    game,group,key=path.lower().split("/",2)
    check(game=="gamedata" and group in {"effect","palweapon","ui"},"unexpected asset "+path)
    if group=="effect" and not (stock/group/key).is_file():
        candidates=index[key.split("/")[-1]]
        check(key.endswith(".dds") and len(candidates)==1,"ambiguous or missing effect "+key)
        key=candidates[0]
        check(key.startswith("tex/"),"not a texture")
    check(all(re.fullmatch(r"[a-z0-9_-][a-z0-9_.-]*",part) for part in key.split("/")),"unsafe name")
    return group,key


def put(store,raw):
    hashes=[]
    for i in range(0,len(raw),BIG):
        part=raw[i:i+BIG]
        digest=sha(part)
        dest=store/digest
        if dest.exists():check(sha(dest.read_bytes())==digest,"store corruption")
        else:dest.write_bytes(part)
        hashes.append(digest)
    return c.dump(dict(schema=1,size=len(raw),chunkSize=BIG,chunks=hashes))


def database(mod,report,original,db,root):
    report.update(tables={},truncated=[],overrides=[],rekeyed=[],identicalDuplicates=0,paddingBytes={},editorMetadata=[])
    edits,wanted=c.compare(original,db,report)
    docs=list(c.split(edits))
    size=sum(len(c.dump(d)) for d in docs)
    check(0<len(edits)<=24576 and size<=6291456,"database budget "+report["id"])
    report.update(edits=len(edits),bytes=size,sha256Edits=sha(c.dump(edits)))
    mod["requires"]["capabilities"].extend(["vk.rules.database@2","vk.save.branch@1"])
    for i,doc in enumerate(docs):
        name=f"content/db{i:03d}.json"
        mod["resources"][f"rules/database/{mod['id']}/{i:03d}"]=name
        (root/name).write_bytes(c.dump(doc))
    c.replay([json.loads((root/f"content/db{i:03d}.json").read_bytes()) for i in range(len(docs))],wanted)


def build(args):
    original=baselines(args.db)
    idx=effect_index(args.stock)
    out=args.out.resolve()
    check(not out.is_relative_to(HERE.parents[3]),"private output only")
    store=out/"store"
    store.mkdir(parents=True,exist_ok=False)
    all_suites={p["id"] for p in json.loads((HERE/"sources.json").read_bytes())["entries"]}
    all_suites.update(p["id"] for p in RELEASES if p["kind"] in {"archive","assets","inherits"} and p["id"]!="dbqw.ymlx_skill")
    reports=[]
    for release in RELEASES:
        if release["kind"]!="assets":continue
        owner=release["id"]
        print(owner,flush=True)
        manifest,files=archive(args.cache,release,args.offline)
        mod={k:release[k] for k in ("id","author","name","version")}
        mod.update(format=1,role="extension",hostApi="^1.0.0",requires=dict(capabilities=["vk.resource.overlay@1"]),resources={})
        root=out/"projects"/owner
        (root/"content").mkdir(parents=True)
        report=dict(release,description=manifest["description"],project="projects/"+owner,assets=[])
        paths={s.lower():s for s in files}
        db={k:files.pop(paths["gamedata/database/"+k.lower()]) for k in FILES if "gamedata/database/"+k.lower() in paths}
        if db:
            mod["conflicts"]=sorted((all_suites|set(manifest["conflicts"]))-{owner})
            database(mod,report,original,db,root)
        else:
            check(owner=="dbqw.ymlx_skill","missing database")
            mod["conflicts"]=sorted(all_suites-set(release["requiresAnyOf"]))
        large=sum(map(len,files.values()))>48<<20
        seen=set()
        for n,(path,blob) in enumerate(files.items()):
            group,key=member(path,args.stock,idx)
            check(key not in seen,"mount alias: "+path)
            seen.add(key)
            original_file=args.stock/group/key
            check(original_file.is_file(),"not a stock member: "+key)
            stock_hash=sha(original_file.read_bytes())
            check(stock_hash!=sha(blob),"unchanged file should not be redistributed")
            if key.endswith(".png"):
                check(blob.startswith(b"\x89PNG\r\n\x1a\n"),"bad PNG")
                check(not (args.stock/group/(key[:-4]+".dds")).exists(),"DDS shadows PNG "+key)
            if key.endswith(".dds"):check(blob.startswith(b"DDS "),"bad DDS")
            use_store=large and len(blob)>SMALL
            src=("stream/" if use_store else "vfs/")+key
            name=f"content/a{n:04d}"+(".json" if use_store else Path(key).suffix)
            (root/name).write_bytes(put(store,blob) if use_store else blob)
            mod["resources"][src]=name
            report["assets"].append(dict(source=path,resource=src,sha256=sha(blob),size=len(blob),stock=stock_hash))
        c.save(root/"mod.json",mod)
        reports.append(report)
        c.save(out/"sources.json",dict(entries=reports))
    print(len(reports),"projects")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("cache","db","stock","out"):p.add_argument("--"+k,type=Path,required=True)
    p.add_argument("--offline",action="store_true")
    build(p.parse_args())
