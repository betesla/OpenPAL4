"""Prepare the signed independent Caravan market, team and persistence fixture."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

TOOLS=Path(__file__).resolve().parents[3]
BASE="pal4.base"
ID="demo.caravan"
ROOK=ID+":rook"
MEDIC=ID+":medic"


def command(args):
    result=subprocess.run([str(x) for x in args],capture_output=True)
    if result.returncode:
        raise RuntimeError((result.stderr+result.stdout).decode("utf8","replace")[:1500])
    return json.loads(result.stdout)["data"]


def dump(data):
    return json.dumps(data,ensure_ascii=False,sort_keys=True,separators=(",",":")).encode()


def contents(formation):
    items=[
        dict(id="herb",kind="restore",name="灵茶",hp=100,mp=20,price=12,stock=2,
             schedule=[dict(**{"from":61002},price=8,stock=4)]),
        dict(id="bow",kind="gear",item="frostbow",slot="weapon",name="霜弦弓",price=40,stock=1),
        dict(id="guide",kind="recruit",character="medic",name="招募青箬",price=50,stock=1),
        dict(id="manual",kind="skill",skill="rain",name="烟雨诀",price=15,stock=1)]
    party=dict(schema=1,persist=1,market=items,actions=[],members=["rook"],
               gear={"frostbow":dict(attack=15,speed=5,skills=["frost"])},
               characters=[
                   dict(id="rook",name="岭舟",model="101",hp=900,maxHp=1100,mp=35,maxMp=75,
                        attack=260,defense=140,speed=160),
                   dict(id="medic",name="青箬",model="103",hp=920,maxHp=920,mp=100,maxMp=100,
                        attack=210,defense=130,speed=150)])
    panel=dict(format=1,id="caravan",title="行商驿站 · 同伴与行囊",controls=[])
    methods=[]

    def add(handler,label,op,**params):
        i=len(methods)
        methods.append(handler)
        panel["controls"].append(dict(id=handler,type="button",text=label,action=handler,value=1,
            x=52+(i%4)*176,y=112+(i//4)*78,width=164,height=62))
        party["actions"].append(dict(event="ui",handler=handler,result=1,
            commands=[dict(op="trade",request=dict(op=op,**params))]))

    add("offers","查看货架","list")
    add("earlyTea","早市买茶 · 12","buy",sku="herb",price=12)
    add("lateTea","晚市买茶 · 8","buy",sku="herb",price=8,ticket="tea.first")
    add("drink","岭舟饮茶","use",sku="herb",id="rook")
    add("buyBow","买霜弦弓 · 40","buy",sku="bow",price=40,ticket="bow.first")
    add("wear","岭舟装备弓","equip",sku="bow",id="rook")
    add("removeBow","卸下弓","unequip",slot="weapon",id="rook")
    add("anotherTea","晚市再买茶 · 8","buy",sku="herb",price=8)
    add("buyBook","买烟雨诀 · 15","buy",sku="manual",price=15,ticket="manual.first")
    add("study","岭舟研习","use",sku="manual",id="rook")
    add("recruit","招募青箬 · 50","buy",sku="guide",price=50,ticket="medic.first")
    add("lead","青箬排首位","move",id="medic",position=0)
    add("rest","青箬离队","leave",id="medic")
    add("returnGuest","青箬归队","join",id="medic")
    resources={"party/caravan":"content/party.json","ui/panels/caravan":"content/ui.json"}
    manifest=dict(format=1,id=ID,version="1.0.0",role="extension",hostApi="^1.0.0",
                  requires=dict(packages={BASE:"^1.0.0"}),
                  provides={"ui.actions":dict(version="1.0.0",multi=True,methods=methods)},
                  entry="src/main.ts",resources=resources)
    program="function init():number{return 0;}\n"
    program+="".join(f"function {fn}(n:number):number{{return n===1 ? 1 : 0;}}\n" for fn in methods)
    files={"mod.json":manifest,"content/party.json":party,"content/ui.json":panel,"src/main.ts":program.encode()}
    resources["control/leader"]="content/leader.json"
    files["content/leader.json"]=dict(schema=1)
    if formation:
        resources["combat/formation"]="content/formation.json"
        files["content/formation.json"]=dict(schema=1,limit=5,guests=[ROOK,MEDIC],enemy_hud=True)
    return files


def build(a):
    if a.out.exists() or a.out.is_relative_to(TOOLS.parents[1]):
        raise ValueError("choose a fresh directory outside the checkout")
    files=contents(a.formation)
    if a.capabilities:
        files["mod.json"]["requires"]["capabilities"]=["vk.party.persist@1","vk.party.market@1"]
    project=a.out/"project"
    for k,v in files.items():
        path=project/k
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(v if isinstance(v,bytes) else dump(v))
    public=json.loads((a.base/"trust.json").read_bytes())[BASE]
    base=a.base/"library"/(BASE+".p4mod")
    command([a.host,"inspect",base,a.base/"trust.json"])
    lib=a.out/"library"
    lib.mkdir()
    item=lib/(ID+".p4mod")
    signed=command([sys.executable,"-B",TOOLS/"build.py",project,item,"--key",a.key,"--host",a.host])
    for where,enable in ((a.out,True),(a.out/"off",False)):
        root=where/"library"
        root.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(base,root/base.name)
        (where/"trust.json").write_bytes(dump({BASE:public,**({ID:signed["publicKey"]} if enable else {})}))
        (where/"profile.json").write_bytes(dump(dict(base=BASE,enabled=[ID] if enable else [])))
        args=[root,where/"trust.json",where/"profile.json",where/"profile.lock"]
        plan=command([a.host,"apply",*args])
        replay=command([a.host,"replay",*args])
        if plan["lockSha256"]!=replay["lockSha256"]:raise RuntimeError("non-reproducible plan")
        print(where.name,plan["lockSha256"])
    receipt=command([a.host,"inspect",item,a.out/"trust.json"])
    if receipt["digest"]!=hashlib.sha256(item.read_bytes()).hexdigest():raise RuntimeError("digest mismatch")
    print("Caravan",receipt["digest"],"guests",a.formation)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for field in ("base","host","key","out"):
        p.add_argument("--"+field,type=lambda x:Path(x).resolve(),required=True)
    p.add_argument("--formation",action="store_true",help="Use the P9 native guest formation bridge")
    p.add_argument("--capabilities",action="store_true",help="Require the registered P9 host capabilities")
    build(p.parse_args())
