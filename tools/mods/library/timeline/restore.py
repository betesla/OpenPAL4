"""Offline restore of ShiZi-OuO's verified rule tables and new graphics. Never loads author code or audio."""
from pathlib import Path
import argparse
import collections
import hashlib
import json
import re
import sys
import zipfile
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec,utils

HERE=Path(__file__).resolve().parent
LIBRARY=HERE.parent
ID="shizi.pal3_battle_demo"
GROUPS={"effect":{".dff",".eft",".dds",".png"},"palactor":{".anm",".tab"}}

def require(ok,message):
    if not ok:raise ValueError(message)

def sha(raw):
    return hashlib.sha256(raw).hexdigest()

def encode(obj):
    return json.dumps(obj,ensure_ascii=False,separators=(",",":"),allow_nan=False).encode("utf8")

def unique(pairs):
    result=dict(pairs)
    require(len(result)==len(pairs),"duplicate key")
    return result

def load(b):
    return json.loads(b,object_pairs_hook=unique)

def verify(source,raw,sig):
    require(len(sig)==64,"invalid signature size")
    pub=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b"\x04"+bytes.fromhex(source["sourceKey"]))
    der=utils.encode_dss_signature(int.from_bytes(sig[:32],"big"),int.from_bytes(sig[32:],"big"))
    pub.verify(der,raw,ec.ECDSA(hashes.SHA256()))
    m=load(raw)
    require(m["id"]==ID and m["author"]==source["author"] and m["version"]==source["version"],"different source")
    return m

def supported(name):
    parts=name.lower().split("/")
    return (len(parts)>2 and parts[0]=="gamedata" and
            (Path(name).suffix.lower() in GROUPS.get(parts[1],set()) or
             parts[1]=="pal3_battle" and name.endswith(".json") or name=="gamedata/database/Pal4db.db"))

def restore(a):
    sys.path.insert(0,str(a.library/"gameplays"))
    import extra,convert as db
    sys.path.insert(0,str(a.library))
    from converters.anm import dense_cycles
    release=load((a.library/"sources.json").read_bytes())["entries"][ID]
    if a.archive:
        with a.archive.open("rb") as src:require(hashlib.file_digest(src,"sha256").hexdigest()==release["sha256"],"archive digest")
        archive=zipfile.ZipFile(a.archive)
        read=archive.read
    else:
        read=lambda name:(a.source/name).read_bytes()
    raw=read("mod.json")
    m=verify(release,raw,read("mod.sig"))
    files={r["path"]:r for r in m["files"]}
    require(len(files)==len(m["files"]),"duplicate source member")
    def get(name):
        row=files[name]
        require(supported(name) and re.fullmatch(r"gamedata/[\w./-]+",name) and
                all(k not in ("",".","..") for k in name.split("/")) and 0<row["size"]<=32<<20,"invalid member "+name)
        data=read(name)
        require(len(data)==row["size"] and sha(data)==row["sha256"],"member digest "+name)
        return data
    tables={Path(k).stem:load(get(k)) for k in files if k.startswith("gamedata/pal3_battle/")}
    require(len(tables)==11,"incomplete recipes")
    if __package__:from .policy import DATABASE,project_combat,upgrade
    else:from policy import DATABASE,project_combat,upgrade
    document=get(DATABASE)
    stock=extra.baselines(a.db)
    metadata=dict(tables={},truncated=[],overrides=[],rekeyed=[],identicalDuplicates=0,paddingBytes={},editorMetadata=[])
    edits,wanted=db.compare(stock,{n:document if n=="Pal4db.db" else (a.db/n).read_bytes() for n in db.FILES},metadata)
    require([x["id"] for x in edits]==[*range(13047,13052),*range(15103,15107)],"unexpected authored records")
    changes=list(db.split(edits))
    db.replay(changes,wanted)
    combos=tables["combos"]["combos"]
    effects={"N4Array","N4Break","N4Slash","N4Hit","N4CutL","N4Bolt"}
    for move in combos:
        hits=move.get("preset_hits",[])
        require(not hits or sum(x["percent"] for x in hits)==100,"unbalanced hits")
        effects.update(x["asset"] for x in hits)
    for asset in effects:require("gamedata/Effect/script/"+asset+".eft" in files,"missing hit "+asset)
    spells=tables["spell_catalog"]["spells"]
    for k,r in wanted["Magic"].items():
        if str(k) not in spells and k not in range(13047,13052):continue
        school=["water","fire","thunder","wind","earth"][r[6]]
        item=spells.setdefault(str(k),dict(element=school,contact="harm"))
        require(item["element"]==school,"magic school mismatch")
        spells[str(k)]=dict(id=k,element=school,contact=item["contact"],name=r[1],mp=r[11],target=r[5],
                           advanced=k>=13047,kind="spell")
    arts=[]
    for k in [5522,15103,15104,15105,15106]:
        r=wanted["Stunt"][k]
        idx=next(i for i in range(4) if r[6+i])
        arts.append(dict(id=k,kind="art",name=r[1],target=r[5],role=["tianhe","lingsha","mengli","ziying"][idx],
                         level=r[6+idx],qi=r[11],need=r[24],advanced=k!=5522))
    profile=dict(balance=tables["balance"],combos=combos,spells=spells,arts=arts,effects=sorted(effects),
        forms=tables["formations"],bonuses=tables["formation_bonuses"],chain=tables["chain_recipes"],
        chainPower=tables["magic_balance"]["chain_power_percent"],proficiency=tables["magic_proficiency"],
        fusions=tables["fusion_recipes"]["fusion"],combat=project_combat(document,db.parse))
    a.out.mkdir(parents=True,exist_ok=False)
    (a.out/"upstream.json").write_bytes(raw)
    (a.out/"upstream.sig").write_bytes(read("mod.sig"))
    root=a.out/"projects"/ID
    store=a.out/"store"
    store.mkdir()
    (root/"content").mkdir(parents=True)
    (root/"src").mkdir()
    mod={k:m[k] for k in ("id","version","name","author","description","conflicts")}
    mod.update(role="extension",hostApi="^1.0.0",format=1,entry="src/main.ts",
        provides={"battle.director":{"version":"1.0.0","structured":{"step":{"input":"json","output":"json"}}}},
        requires={"packages":{"pal4.base":"^1.0.0"},"capabilities":["vk.combat.formation@1","vk.rules.database@2","vk.save.branch@1","vk.battle.director@1","vk.resource.overlay@1"]},
        settings={k:{"type":"bool","default":False} for k in ("autoplay","active")},resources={})
    resources=mod["resources"]
    def doc(key,name,data):
        resources[key]="content/"+name+".json"
        (root/resources[key]).write_bytes(encode(data))
    doc("combat/formation","formation",dict(schema=1,limit=4))
    doc("battle/director","director",dict(schema=1,loadout=True,effects=sorted(effects),learnable=list(range(13047,13052))))
    for i,chunk in enumerate(changes):doc("rules/database/"+ID+"/"+str(i),"database"+str(i),chunk)
    (root/"src/main.ts").write_bytes((HERE/"director.ts").read_bytes()+b"\nconst DATA:any="+encode(profile)+b";\n")
    paths={}
    targets=set()
    def add(key,data):
        require(key not in targets and re.fullmatch("[a-z0-9_./-]+",key),"collision or invalid path "+key)
        targets.add(key)
        digest=sha(data)
        if digest not in paths:
            kind="stream" if len(data)>65536 else "vfs"
            name="content/r%04d.%s"%(len(paths),"json" if kind=="stream" else "bin")
            paths[digest]=(name,kind)
            (root/name).write_bytes(extra.put(store,data) if kind=="stream" else data)
        name,kind=paths[digest]
        resources[kind+"/"+key]=name
    clips=collections.defaultdict(set)
    signed={n.lower() for n in files if supported(n)}
    report=collections.Counter()
    for name in sorted(files):
        if not supported(name):
            report["excluded"]+=1
            continue
        _,group,key=name.lower().split("/",2)
        if group not in GROUPS:continue
        data=get(name)
        stockPath=(a.actors if group=="palactor" else a.effects)/key
        if stockPath.is_file() and sha(stockPath.read_bytes())==sha(data):
            report["stock"]+=1
            continue
        if group=="palactor":
            model=key.split("/")[0]
            if key.endswith(".tab"):
                links=re.findall(rb"\$([^{}\r\n]+\.anm)\}",data,re.I)
                require(links and len(links)==data.lower().count(b".anm"),"invalid tab "+key)
                for link in links:
                    clip=link.decode("ascii").lower()
                    require(re.fullmatch(r"[a-z0-9_-]+\.anm",clip) and
                        ("gamedata/palactor/"+model+"/"+clip in signed or (a.actors/model/clip).is_file()),
                        "missing motion "+model+"/"+clip)
                report["motionRefs"]+=len(links)
            require((a.actors/model/(model+".dff")).is_file(),"base body missing: "+model)
            if key.endswith(".anm"):
                data=dense_cycles(data)
                if not stockPath.is_file():clips[model].add(Path(key).stem)
        if key.isascii():add(key,data)
        else:
            for codec in ("utf8","gbk"):
                rawkey=key.encode(codec)
                require(len(rawkey)<=50 and b"\\" not in rawkey,"unsupported narrow key")
                add("legacy-bytes/"+rawkey.lower().hex(),data)
        report[group]+=1
    for model,names in clips.items():add(model+"/animations-extra.lst",("\n".join(sorted(names))+"\n").encode())
    for name,data in upgrade(release,mod,load((root/"content/director.json").read_bytes())).items():
        (root/name).write_bytes(data)
    receipt={"source":release,"manifest":sha(raw),"policy":sha(encode(profile)),"members":dict(report),
        "blocks":len(list(store.iterdir())),"models":{k:sorted(v) for k,v in clips.items()},
        "files":{f.relative_to(root).as_posix():sha(f.read_bytes()) for f in root.rglob("*") if f.is_file()}}
    (a.out/"timeline.json").write_bytes(encode(receipt))
    print(ID,len(edits),len(resources),len(clips),receipt["blocks"],dict(report))

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    inputs=parser.add_mutually_exclusive_group(required=True)
    inputs.add_argument("--archive",type=Path)
    inputs.add_argument("--source",type=Path,help="locally unpacked verified manifest, signature and non-audio members")
    parser.add_argument("--library",type=Path,default=LIBRARY)
    for key in ("actors","effects","db","out"):parser.add_argument("--"+key,type=Path,required=True)
    restore(parser.parse_args())
