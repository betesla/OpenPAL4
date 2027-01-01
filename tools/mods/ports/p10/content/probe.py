"""Private signed material library, forge, equipment and real combat item replay."""
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS=Path(__file__).resolve().parents[3]
REPO=TOOLS.parents[1]
BASE="pal4.base"
FORGE="demo.forge"
ORE="demo.copper"
BATTLE="demo.sundial"
TARGET="player:1001"


def write(path,value):
    path.parent.mkdir(parents=True,exist_ok=True)
    data=json.dumps(value,ensure_ascii=False,sort_keys=True,separators=(",",":")).encode() if not isinstance(value,str) else value.encode()
    path.write_bytes(data)


def require(ok,why):
    if not ok:raise ValueError(why)


def run(*args):
    reply=subprocess.run(list(map(str,args)),capture_output=True)
    require(not reply.returncode,(reply.stdout+reply.stderr)[:1500].decode("utf8","replace"))
    return json.loads(reply.stdout)["data"]


def declaration(owner):
    return dict(format=1,id=owner,version="1.0.0",role="extension",hostApi="^1.0.0",
        requires=dict(packages={BASE:"^1.0.0"},capabilities=["vk.party.persist@1","vk.party.market@1","vk.party.content@1"]),
        resources={"party/"+owner:"content/items.json"})


def workshop(author):
    doc=declaration(FORGE)
    doc["requires"]["packages"][ORE]="^1.0.0"
    doc["entry"]="src/main.ts"
    doc["resources"]["ui/panels/forge"]="content/panel.json"
    names=[]
    doc["provides"]={"ui.actions":dict(version="1.0.0",multi=True,methods=names)}
    panel=dict(format=1,id="forge",title="锻炉 · 玩家私有制作",controls=[])
    party=dict(schema=1,persist=1,actions=[],gear={"cloud":dict(attack=23,defense=11,speed=6)},
        content=dict(
            imports=[{"id":"ore","from":ORE+":ore","author":author}],
            items=[dict(id="sabre",name="流云刃",kind="gear",item="cloud",slot="weapon",sell=9),
                   dict(id="tea",name="醒神露",kind="battle",attack=90,defense=25,speed=5,sell=3)],
            recipes=[dict(id="blade",name="铸刃",inputs={"ore":2},outputs={"sabre":1}),
                     dict(id="brew",name="炼露",inputs={"ore":1},outputs={"tea":1})]))

    def add(name,label,op,**kw):
        i=len(names)
        names.append(name)
        panel["controls"].append(dict(id=name,text=label,type="button",action=name,value=1,
            x=35+(i%3)*246,y=105+(i//3)*86,width=230,height=64))
        party["actions"].append(dict(event="ui",handler=name,result=1,
            commands=[dict(op="trade",request=dict(op=op,**kw))]))

    add("listGoods","查看库存","list")
    add("buyOre","买四份矿料 · 20","buy",sku="ore",quantity=4,price=5,ticket="ore.first")
    add("sellOre","卖一份矿料 · 3","sell",sku="ore",price=3,ticket="ore.resale")
    add("forgeBlade","铸流云刃 · 矿料 2","craft",recipe="blade",ticket="blade.first")
    add("brewTea","炼醒神露 · 矿料 1","craft",recipe="brew",ticket="tea.first")
    add("equipBlade","天河装备流云刃","equip",sku="sabre",id=TARGET)
    add("storeBlade","天河收起流云刃","unequip",slot="weapon",id=TARGET)
    add("reserveTea","天河下战用药","prepare",id=TARGET,sku="tea")
    add("resetTea","撤回用药","unprepare",id=TARGET)
    add("sellBlade","出售流云刃 · 9","sell",sku="sabre",price=9)
    add("sellTea","出售醒神露 · 3","sell",sku="tea",price=3)
    add("brewAgain","再炼一份 · 矿料 1","craft",recipe="brew")
    program="function init():number{return 0;}\n"+"".join(
        f"function {name}(x:number):number{{return x===1?1:0;}}\n" for name in names)
    return {"mod.json":doc,"content/items.json":party,"content/panel.json":panel,"src/main.ts":program}


def build(a):
    root=a.out
    library=root/"library"
    library.mkdir(parents=True)
    base=a.base/"library"/(BASE+".p4mod")
    run(a.host,"inspect",base,a.base/"trust.json")
    shutil.copyfile(base,library/base.name)
    trust={BASE:json.loads((a.base/"trust.json").read_bytes())[BASE]}

    def sign(owner,files,key):
        project=root/"source"/owner
        for name,data in files.items():write(project/name,data)
        pkg=library/(owner+".p4mod")
        report=run(sys.executable,"-B",TOOLS/"build.py",project,pkg,"--key",key,"--host",a.host)
        trust[owner]=report["publicKey"]
        print(owner,hashlib.sha256(pkg.read_bytes()).hexdigest())

    copper=dict(schema=1,persist=1,content=dict(items=[
        dict(id="ore",kind="material",name="赤铜",price=5,sell=3,stock=16,shared=True)]))
    sign(ORE,{"mod.json":declaration(ORE),"content/items.json":copper},a.supplier_key or a.key)
    sign(FORGE,workshop(trust[ORE]),a.key)
    demo=TOOLS/"battle/demo.sundial"
    rules=json.loads((demo/"content/turns.json").read_bytes())
    rules["automatic"]=True
    sign(BATTLE,{"mod.json":json.loads((demo/"mod.json").read_bytes()),
                 "src/main.ts":(demo/"src/main.ts").read_text("utf8"),"content/turns.json":rules},a.key)
    write(root/"trust.json",trust)
    for owner in trust:run(a.host,"inspect",library/(owner+".p4mod"),root/"trust.json")
    write(root/"profile.json",dict(base=BASE,enabled=[ORE,FORGE,BATTLE]))
    args=library,root/"trust.json",root/"profile.json",root/"profile.lock"
    plan=run(a.host,"apply",*args)
    require(run(a.host,"replay",*args)["lockSha256"]==plan["lockSha256"],"lock not reproducible")
    write(root/"apply.json",plan)
    print("PASS real signed preflight",plan["lockSha256"])


def audit(path):
    """Inspect the real pre-battle recovery independently of the UI."""
    sys.path.insert(0,str(REPO/"game/tests/mods"))
    from layer_receipts import Reader,audit as check_layer
    data=path.read_bytes()
    summary=check_layer(data)
    r=Reader(data)
    r.take(8)
    for _ in range(5):r.text()
    r.blob(64<<20);r.blob(1<<20);r.blob(64<<10)

    def body(reader):
        baseline,schema=reader.text(),reader.word()
        for _ in range(reader.count(64)):reader.text()
        return baseline,schema,reader.checked()

    for _ in range(r.count()):
        owner,author=r.text(),r.text()
        baseline,schema,payload=body(r)
        if owner!=FORGE:continue
        require((baseline,schema)==("pal4.records:1",1),"missing private directory")
        sub=Reader(payload)
        require(sub.take(8)==b"P4REC001","bad directory version")
        for _ in range(sub.count()):
            space,instance=sub.text(),sub.text()
            kind,version,contents=body(sub)
            if (space,instance)!=("party","default"):continue
            require((kind,version)==("party.1",1),"unsupported party")
            row=Reader(contents)
            require(row.text()=="P4PTY001","unknown party version")
            doc=json.loads(bytes(row.blob(1<<20)))
            ledger=Reader(row.blob())
            row.finish()
            require(doc["owner"]==owner and doc["author"]==author and ledger.take(4)==b"P4L2" and
                    ledger.text()==owner,"wrong payment identity")
            amounts={}
            for _ in range(ledger.count(100000)):
                ticket,world,sku=ledger.text(),ledger.text(),ledger.text()
                ledger.word(8)
                require(world==BASE and sku=="ore" and ticket not in amounts and ledger.word()==0,"bad transaction")
                amounts[ticket]=ledger.word(8,signed=True)
                require(ledger.word()==0,"unexpected native items")
            ledger.finish()
            require(amounts=={"ore.first":-20,"ore.resale":3},"wrong private buy/sell ledger")
            require(len(doc["receipts"])==10 and doc["worn"]=={TARGET:{"weapon":"sabre"}} and
                    doc["content"]["prepared"]=={TARGET:"tea"} and
                    set(doc["content"]["recipes"])=={"blade","brew"} and
                    json.loads(doc["content"]["imports"]["ore"])["from"]==ORE+":ore","incomplete private archive")
            return dict(ledger=amounts,party=doc,head=summary)
    raise ValueError("missing forge account")


def check_target(path):
    # Several real M01/1 saves have identical story and wallet, but a
    # different active character. A reservation must never follow the leader.
    if not path.exists():return
    players=set()
    for line in path.read_text("utf8",errors="replace").splitlines():
        if not line.strip():continue
        try:row=json.loads(line)
        except json.JSONDecodeError:continue # trace may end mid-line after a forced stop
        for actor in row.get("actors",[]):
            if actor.get("player") and actor.get("record_id"):
                players.add("player:"+str(actor["record_id"]))
    if players and TARGET not in players:
        raise ValueError(f"the item is reserved for {TARGET}, but the real party is {sorted(players)}; "
                         "use the M01/1 10600 slot with Yun Tianhe (leader=0), not another character's slot")


def play(a):
    sys.path.insert(0,str(TOOLS/"story"))
    from voyage import launch
    original=a.slot.read_bytes()
    route=["--route",REPO/"game/tests/routes/vk_story_fixtures/opening_inputs.txt",
           "--route-waypoints",TOOLS/"combat/m01-field.txt","--test-route-camera-relative",
           "--test-combat-inputs","--test-combat-seed",1,"--test-combat-normal",
           "--test-combat-input-interval",3,"--audio-backend","null","--test-seconds",135,
           "--width",800,"--height",450,"--test-loaded-story",10600,"--test-story-speed-10x","--test-combat-speed-10x"]

    def probe(folder,slot,actions,until,equipped=True):
        dest=a.out/folder
        raw=slot.read_bytes()
        steps=[dict(owner=FORGE,handler=op.lstrip("!"),ok=not op.startswith("!")) for op in actions]
        try:
            launch(a.exe,a.data,slot,a.profile,dest,until,timeout=200,route=route,
                   env_extra={"PAL4_TEST_PARTY_UI":json.dumps(steps)})
        except (RuntimeError,TimeoutError):
            check_target(dest/"logs/combat-inputs.jsonl")
            raise
        if folder!="prepare":check_target(dest/"logs/combat-inputs.jsonl")
        log=(dest/"logs/runtime.log").read_text("utf8",errors="replace")
        require(slot.read_bytes()==raw==(dest/"private/save/0.dat").read_bytes(),"changed source slot")
        require(not any(err in log for err in ("party sync rejected","fatal=","SAVE_LAYER_SUSPENDED",
              "battle.framework rollback","battle.framework cancel")),"player rejected transaction")
        require(log.count("party request rejected:")==sum(x.startswith("!") for x in actions),"wrong rejection count")
        proofs=re.findall(r"^party proof=(.+)$",log,re.M)
        require(len(proofs)==1,"missing proof")
        proof=json.loads(proofs[0])
        gear={TARGET:{"weapon":"sabre"}} if equipped else {}
        require(proof["balance"]==43 and proof["content"][FORGE]["prepared"]=={TARGET:"tea"} and
            proof["content"][FORGE]["equipment"]==gear,"wrong private transaction")
        offers={row["key"]:row for row in proof["offers"]}
        require(offers[FORGE+":ore"]["sold"]==4 and offers[ORE+":ore"]["sold"]==0 and
            all(row["owned"]==int(not equipped and key==FORGE+":sabre") for key,row in offers.items()),
            "item supply leaked or duplicated")
        return log

    log=probe("prepare",a.slot,["!forgeBlade","buyOre","buyOre","sellOre","sellOre","forgeBlade","brewTea",
        "!brewAgain","equipBlade","!sellBlade","storeBlade","equipBlade","reserveTea","!sellTea",
        "resetTea","reserveTea","listGoods"],"party proof=")
    require(log.count("party commit owner="+FORGE)==10,"unexpected number of commits")
    saved=a.out/"prepare/private/.resume/save/0.dat"
    write(a.out/"archive.json",audit(saved))
    battle=probe("fight",saved,["buyOre","sellOre","forgeBlade","brewTea","!sellTea","listGoods"],
                 "state exchange PALIV_COMBAT -> PALIV_SCENE")
    require("party commit owner=" not in battle,"replay charged twice")
    def dose(trace):
        hits=re.findall(r"party item consumed owner=demo\.forge sku=tea target=player:1001 .*?attack=(\d+)->(\d+) defense=(\d+)->(\d+) speed=(\d+)->(\d+)",trace)
        require(len(hits)==1 and re.search(r"battle.framework commit .*result=1",trace),"not a single victory dose")
        row=list(map(int,hits[0]))
        require([row[i+1]-row[i] for i in (0,2,4)]==[90,25,5],"wrong buff")
        require("party checkpoint revision=" in trace,"no party checkpoint")
        return row
    row=dose(battle)
    if a.compare:
        baseline=dose(probe("unequipped",saved,["storeBlade","listGoods"],
                            "state exchange PALIV_COMBAT -> PALIV_SCENE",False))
        require([row[i]-baseline[i] for i in (0,2,4)]==[23,11,6],"private blade projection did not reach battle")
        print("PASS paired equipment deltas",baseline,row)
    require(a.slot.read_bytes()==original,"source DAT changed")
    print("PASS private trade + craft + equipped recovery + combat buffs",row)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(required=True,dest="mode")
    path=lambda p:Path(p).resolve()
    sub.add_parser("audit").add_argument("file",type=path)
    for mode,keys in (("build","base host key out"),("play","profile exe data slot out")):
        cmd=sub.add_parser(mode)
        for key in keys.split():cmd.add_argument("--"+key,type=path,required=True)
        if mode=="build":cmd.add_argument("--supplier-key",type=path)
        else:cmd.add_argument("--compare",action="store_true",help="also replay the same real encounter with the blade removed")
    args=parser.parse_args()
    if args.mode=="audit":
        print(json.dumps(audit(args.file),sort_keys=True))
        raise SystemExit(0)
    require(not args.out.exists() and not args.out.is_relative_to(REPO),"choose a fresh private output directory")
    (build if args.mode=="build" else play)(args)
