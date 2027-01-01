"""Restore Aither's signed non-audio companion edition. Never loads an executable."""
from pathlib import Path
import argparse, hashlib, json, re, sys, zipfile

ID="aither.xuanxiao_party"
HERE=Path(__file__).resolve().parent
def need(ok,why):
    if not ok:raise ValueError(why)

def digest(b):
    return hashlib.sha256(b).hexdigest()

def encode(doc):
    return json.dumps(doc,ensure_ascii=False,allow_nan=False,separators=(",",":")).encode()

def restore(src,stock,dest,library):
    sys.path.insert(0,str(library/"gameplays"))
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec,utils
    import extra,convert as db
    info=json.loads((library/"sources.json").read_bytes())["entries"][ID]
    with src.open("rb") as h:need(hashlib.file_digest(h,"sha256").hexdigest()==info["sha256"],"archive drift")
    with zipfile.ZipFile(src) as z:
        raw=z.read("mod.json")
        signature=z.read("mod.sig")
        pub=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b"\x04"+bytes.fromhex(info["sourceKey"]))
        need(len(signature)==64,"signature length")
        der=utils.encode_dss_signature(int.from_bytes(signature[:32],"big"),int.from_bytes(signature[32:],"big"))
        pub.verify(der,raw,ec.ECDSA(hashes.SHA256()))
        m=json.loads(raw)
        need(m["id"]==ID and m["version"]==info["version"] and m["author"]==info["author"],"identity drift")
        need(m["dependencies"]==[{"id":"aither.pocket_shop","min_version":"0.1.24"}],"dependency drift")
        need(len(m["files"])==113 and len(z.infolist())==115,"wrong inventory")
        files={}
        for e in m["files"]:
            k=e["path"]
            need(k not in files and all(v not in ("",".","..") and ":" not in v and "\\" not in v for v in k.split("/")),"unsafe member")
            data=z.read(k)
            need(len(data)==e["size"] and digest(data)==e["sha256"],"bad member: "+k)
            files[k]=data
    base=extra.baselines(stock)["Pal4db.db"]["tables"]
    addon=db.parse(files.pop("gamedata/database/Pal4db.db"))["tables"]
    changes={}
    for name,table in base.items():
        new=addon[name]
        if table["rows"]==new["rows"]:continue
        source=db.templates[name][0]
        need([f["name"] for f in new["fields"]]==list(db.columns[name]),"schema changed")
        changes[name]={r[0]:r for r in new["rows"] if source.get(r[0])!=r}
    need({k:list(v) for k,v in changes.items()}==dict(Role=[1005],Equip=[3690],Property=[3261],
         Skill=list(range(17190,17195)),Stunt=[5834,5839,15100,*range(15103,15110)]),"changed recipe")
    role=changes.pop("Role")[1005]
    sword=changes["Equip"][3690]
    # Preserve the seven private actions without taking the timeline edition's four original IDs.
    rekey={i:i+10000 for i in range(15103,15110)}
    edits=[];wanted={}
    for name,rows in changes.items():
        source=db.templates[name][0]
        wanted[name]=source.copy()
        for old,row in rows.items():
            k=rekey.get(old,old) if name=="Stunt" else old
            row=[k]+row[1:]
            edit=dict(table=name,id=k)
            if old in source:template=old
            else:
                need(k not in source,"id in use")
                template=db.nearest(name,tuple(row[1:]))
                edit.update(clone=template,name=name.lower()+"_"+str(k))
            edit["set"]={key:db.delta(source[template][i],row[i]) for key,i in db.columns[name].items()
                         if i and row[i]!=source[template][i]}
            edits.append(edit)
            wanted[name][k]=row
    chunks=list(db.split(edits));db.replay(chunks,wanted)
    party=dict(schema=1,persist=1,characters=[dict(id="member",name=role[1],model=role[3],hp=role[10],mp=role[12],
               attack=role[13],defense=role[14],speed=role[15])],gear={"sword":dict(attack=sword[23],defense=sword[24],speed=sword[25])},
               companions=[dict(id="member",token=3261,weapon="sword",weaponName=sword[2],weaponModel=sword[7],weaponId=sword[0],
               curve=1004,powerFrom=36,luck=role[16],spirit=role[17],weaponLuck=sword[26],weaponSpirit=sword[27],
               stunts=list(rekey.values()),scaleSkills=sorted({changes["Stunt"][i][10] for i in rekey if changes["Stunt"][i][5] in (2,4)}))])
    shop=json.loads(files.pop("gamedata/pocket-shop/"+ID+".json"))
    party["companions"][0].update(equipmentRole=4,field=dict(
        clip="J02",effect="H_XS001",strike=280,end=790,radius=380,height=120,seconds=10,
        from_="M06",to="M05",low=[-2900,850,-2450],high=[-2550,890,-2150],
        landing=[-2786.541748046875,869.3861083984375,-2361.322021484375],yaw=318,
        atlas="companion-ui/"+ID+".tga",
        crops=[[0,0,289,566],[0,711,480,65],[0,570,480,68],[773,551,121,113],[897,551,122,113]]))
    field=party["companions"][0]["field"]
    field["from"]=field.pop("from_")
    need(shop=={"schema":1,"goods":[{"shelf":"items","item_id":3261}]},"wrong stock")
    dest.mkdir(parents=True,exist_ok=False)
    root=dest/"projects"/ID
    (root/"content").mkdir(parents=True)
    store=dest/"store";store.mkdir()
    mod={k:m[k] for k in ("id","version","name","author","homepage","conflicts")}
    mod.update(format=1,hostApi="^1.0.0",role="extension",resources={},description=info["description"],
        requires={"packages":{"pal4.base":"^1.0.0","aither.pocket_shop":"^0.1.24"},
        "capabilities":["vk.party.recruit@1","vk.trade.catalog@1","vk.rules.database@2","vk.save.branch@1",
                        "vk.combat.formation@1","vk.resource.overlay@1","vk.interaction@1","vk.party.persist@1"]})
    if __package__:from .career import enrich
    else:from career import enrich
    enrich(party,mod,info,role,sword,changes["Stunt"],rekey)
    resources=mod["resources"]
    def emit(key,label,data):
        need(key not in resources,"duplicate "+key)
        resources[key]="content/"+label
        (root/resources[key]).write_bytes(data)
    emit("party/"+ID,"party.json",encode(party))
    emit("combat/formation","formation.json",encode(dict(schema=1,limit=5,guests=[ID+":member"])))
    emit("control/leader","leader.json",encode({"schema":1}))
    emit("interaction/leader","town.json",(library/"aither.town_leader/content/policy.json").read_bytes())
    emit("trade/supply/"+ID,"shop.json",encode(shop))
    for i,d in enumerate(chunks):emit("rules/database/"+ID+"/"+str(i),"rules"+str(i)+".json",encode(d))
    emit("credits/"+ID,"license.txt",files.pop("bin/LICENSE-ShiZi.txt"))
    files.pop("bin/xx_five.dll") # verified bytes, never executed or installed
    ui=files.pop("gamedata/xuanxiao_ui.cpk")
    need(len(ui)==5243039 and ui[1048704:1048707]==b"\0\0\2","unrecognized author UI")
    files["gamedata/Effect/companion-ui/"+ID+".tga"]=ui[1048704:1048704+18+1024*1024*4]
    for model in ("986","987"):
        p="gamedata/PALActor/"+model+"/"
        refs=re.findall(rb"\$([A-Za-z0-9_-]+)\.anm\}",files[p+model+".tab"])
        need(refs and {s.decode() for s in refs}=={Path(k).stem for k in files if k.startswith(p) and k.endswith(".anm")},"missing clip "+model)
        files[p+"animations.lst"]=b"\n".join(refs)+b"\n"
    aliases={}
    for k,b in sorted(files.items()):
        _,area,key=k.lower().split("/",2)
        need(area in ("palactor","palweapon","effect") and re.fullmatch("[a-z0-9_./-]+",key),"unexpected signed resource")
        stream=len(b)>65536
        kind="stream/" if stream else "vfs/"
        if digest(b) in aliases:
            need(kind+key not in resources,"alias collision")
            resources[kind+key]=aliases[digest(b)]
        else:
            label="r%03d."%len(aliases)+("json" if stream else "bin")
            emit(kind+key,label,extra.put(store,b) if stream else b)
            aliases[digest(b)]=resources[kind+key]
    (root/"mod.json").write_bytes(encode(mod))
    (dest/"upstream.json").write_bytes(raw);(dest/"upstream.sig").write_bytes(signature)
    tree={p.relative_to(root).as_posix():digest(p.read_bytes()) for p in root.rglob("*") if p.is_file()}
    (dest/"receipt.json").write_bytes(encode(dict(sha256=info["sha256"],files=tree,keys=rekey)))
    print("members",len(m["files"]),"patches",len(edits),"resources",len(resources),"blocks",len(list(store.iterdir())))
    print(digest(json.dumps(tree,sort_keys=True).encode()))

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--library",type=Path,default=HERE.parent)
    for name in ("archive","db","out"):p.add_argument("--"+name,type=Path,required=True)
    a=p.parse_args()
    restore(a.archive,a.db,a.out,a.library)
