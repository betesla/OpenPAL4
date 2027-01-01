"""Author DB rows, not VK donor slots, are the source of the signed sheet."""
VERSION="0.9.46"

def enrich(party,mod,info,role,sword,stunts,rekey):
    def traits(row,start):
        x=row[start:start+35]
        if len(x)!=35:raise ValueError("short role/equip row")
        return dict(gain=x[1],elements=x[8:13],attack=x[13:19],
                    extract=x[19:25],react=x[25:31],rates=x[31:35])
    c=party["companions"][0]
    if c["stunts"]!=list(rekey.values()) or c.get("sheet") or sword[0]!=c["weaponId"]:
        raise ValueError("incompatible companion source")
    arts=[]
    for old,new in rekey.items():
        r=stunts[old]
        if r[0]!=old or any(r[6:10]):raise ValueError("unexpected learning rule")
        arts.append(dict(id=new,name=r[1],target=r[3],skill=r[10],cost=r[11]))
    if {s["skill"] for s in arts if s["skill"] in c["scaleSkills"]}!=set(c["scaleSkills"]):
        raise ValueError("unexpected skill scaling")
    c["sheet"]=dict(actor=traits(role,10),weapon=traits(sword,20),arts=arts)
    mod["origin"]=dict(id=mod["id"],**{k:info[k] for k in ("version","author","sourceKey","sha256")})
    mod["version"]=VERSION
