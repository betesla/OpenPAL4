"""One generation path for fresh restores and verified migrations from the last VK port."""
import json

VERSION="1.2.8"
DATABASE="gamedata/database/Pal4db.db"
DATABASE_SHA="7b6560b1b1e95874aee6876f591c10d2544ae997cc4463eac85347370fb74b03"

def project_combat(document,parse):
    """Project only numerical fallback values from the exact reviewed signed edition."""
    import hashlib
    if hashlib.sha256(document).hexdigest()!=DATABASE_SHA:raise ValueError("unexpected combat database")
    tables=parse(document)["tables"]
    def rows(table):return {r[0]:r for r in tables[table]["rows"]}
    skill=rows("Skill")
    magic=rows("Magic")
    spells={}
    for i in [*range(5000,5030),*range(13047,13052)]:
        link=skill[magic[i][10]]
        if link[4]==9116:spells[str(i)]=round(link[8],6)
    fields={c["name"]:n for n,c in enumerate(tables["Monster"]["fields"])}
    schools=["WATER","FIRE","THUNDER","AIR","EARTH"]
    columns={"elements":[fields["EFE_"+k] for k in schools]}
    for key in ("additional","extract","react"):
        columns[key]=[fields["CA_ATTACK_"+k+"_"+key.upper()] for k in ["PHYSICAL",*schools]]
    units={str(i):{k:[round(r[j],6) for j in ix] for k,ix in columns.items()}
           for i,r in rows("Monster").items()}
    config=rows("CombatFormulaConfig")
    return dict(monsters=units,spellScale=spells,attack=round(config[1][1],6),
                physical=round(config[4][1],6),magic=round(config[6][1],6),ultimate=skill[7422][8])

def encode(obj):
    return json.dumps(obj,ensure_ascii=False,separators=(",",":"),allow_nan=False).encode("utf8")

def upgrade(release,mod,controller):
    # Preserve the upstream identity. No author signature covers this port.
    mod["origin"]={"id":mod["id"],**{k:release[k] for k in ("author","version","sha256","sourceKey")}}
    mod["version"]=VERSION
    mod["description"]="VK 独立移植：四人出战、行动条、五灵换位、合击、双人连携、融合、终极特技和第七格仙术。战中 H 切换等待/即时，Shift 查看倍率，也可触屏操作。沿用原作者规则资料，非原版 DLL 或逐帧复刻。使用独立存档，停用其它战斗接管包。"
    capabilities=mod["requires"]["capabilities"]
    if "vk.combat.lineup@1" not in capabilities:capabilities.append("vk.combat.lineup@1")
    settings=mod["settings"]
    for k in ("use_pal3_engine","use_four_party","enable_wuling_formation","enable_combo_aid",
              "enable_dual_magic","enable_gamepad","use_file_balance","combat_numbers","skill_help"):
        settings[k]={"type":"bool","default":True}
    for k in ("atb_speed_scale","enemy_hp_scale","enemy_speed_scale"):
        settings[k]={"type":"int","default":10,"min":5,"max":30}
    settings.update(skill_camera=dict(type="bool",default=False),
                    light_camera=dict(type="bool",default=True),
                    soften_flash=dict(type="bool",default=False),
                    image_echo=dict(type="bool",default=True),
                    quality=dict(type="int",default=2,min=0,max=3),
                    sound_lead_ms=dict(type="int",default=150,choices=list(range(0,251,10))),
                    camera_shake=dict(type="int",default=35,choices=list(range(0,101,5))))
    # Audio-only EFT references point at the player's ordinary original
    # one-shot samples. No wave, bank, DLL or author soundtrack is imported.
    for name in ("HBWE076","HBWE118","HBWE160","HBWE163","ZMWE167","ZMWG001",
                 "N4WE082","N4WE095","N4WE174","N4WD004","N4ShadowBlade","HBTrail"):
        path="/"+name.lower()+".eft"
        if not any(k.endswith(path) for k in mod["resources"]):raise ValueError("missing signed cue "+name)
        if name not in controller["effects"]:controller["effects"].append(name)
    controller.update(presentation=True,enabledBy="use_pal3_engine",gamepadBy="enable_gamepad",bindings={
        "H":8,"Shift":9,"Pad.back":7,"Pad.rightstick":15,"Pad.b":11,
        "Pad.rb+dpright":2,"Pad.rb+dpleft":10,"Pad.rb+leftstick":28,
        "Pad.rb+leftshoulder":27,"Pad.lb+rightshoulder":27,
        "Pad.rt+dpright":2,"Pad.rt+dpleft":10,"Pad.rt+leftstick":28,
        "Pad.lt+rt":27,"Pad.lt+back":7
    })
    controller["affinity"]=True
    lineup=dict(format=1,title="出战",keyboard="F10",gamepad="Pad.Y",
                setting="use_four_party",fieldButton=True,modes=[{"limit":3},{"limit":4}])
    mod["resources"]["combat/formation-control"]="content/lineup.json"
    return {"mod.json":encode(mod),"content/director.json":encode(controller),"content/lineup.json":encode(lineup)}
