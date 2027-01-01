"""Hidden PC chapter replay: private purchases, gear, recruitment, reboot, unplug, remount."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

from fixture import ID,ROOK,MEDIC,TOOLS,dump

sys.path.insert(0,str(TOOLS/"story"))
sys.path.insert(0,str(TOOLS.parents[1]/"game/tests/mods"))
from voyage import launch,REPO
from layer_receipts import Reader,audit,receipts,require

def character(doc,who):
    return next(c for c in doc["characters"] if c["id"]==who)


def validate(doc,balance):
    require(doc["members"]==[MEDIC,ROOK],"recruitment or position changed")
    require(doc["balance"]==balance-113,"debit mismatch")
    c=character(doc,ROOK)
    require(c["equipment"]=={"weapon":"frostbow"} and c["skills"]==["rain","frost"] and
            [c[k] for k in ("hp","mp","attack","speed")]==[1000,55,275,165],"bad party projection")
    offers={row["id"]:row for row in doc["offers"]}
    require(offers["herb"]["stock"]==3 and offers["herb"]["price"]==8 and
            offers["herb"]["owned"]==0 and offers["bow"]["owned"]==0 and
            offers["manual"]["owned"]==0 and offers["guide"]["owned"]==1,"bad private quantities")


def archive(path,expected=None):
    data=path.read_bytes()
    record=audit(data)
    r=Reader(data)
    r.take(8)
    for _ in range(5):r.text()
    r.blob(64<<20);r.blob(1<<20);r.blob(64<<10)
    def body(reader):
        kind,schema=reader.text(),reader.word()
        for _ in range(reader.count(64)):reader.text()
        return kind,schema,reader.checked()
    for _ in range(r.count()):
        owner,signer=r.text(),r.text()
        kind,version,payload=body(r)
        if owner!=ID:continue
        require(kind=="pal4.records:1" and signer and version==1,"party directory missing")
        directory=Reader(payload)
        require(directory.take(8)==b"P4REC001","unsupported directory")
        for _ in range(directory.count()):
            space,instance=directory.text(),directory.text()
            name,v,row=body(directory)
            if (space,instance)!=("party","default"):continue
            require(name=="party.1" and v==1,"not a P9 party")
            p=Reader(row)
            require(p.text()=="P4PTY001","unknown party wire version")
            info=json.loads(bytes(p.blob(1<<20)))
            debit=receipts(p.blob(),owner,1)
            p.finish()
            require(info["owner"]==owner and info["author"]==signer,"identity drift")
            purchases={k:json.loads(v) for k,v in info["receipts"].items() if json.loads(v)["op"]=="buy"}
            require(set(purchases)==set(debit),"payment identity mismatch")
            for key,req in purchases.items():
                require(req["sku"]==debit[key]["operation"] and
                        req["price"]*req.get("quantity",1)==debit[key]["amount"],"unbalanced receipt: "+key)
            if expected is not None:
                if expected!="audit":
                    require({k:r["amount"] for k,r in debit.items()}==expected,"slot payment leakage")
                return dict(record=record,party=info,charges=debit)
            require(len(debit)==4 and sum(r["amount"] for r in debit.values())==113,"unbalanced purchase")
            require(info["characters"][ROOK]["skills"]==["rain"],"derived gear skill was serialized")
            require(info["characters"][MEDIC]["position"]==0 and info["characters"][ROOK]["position"]==1,
                    "order did not survive")
            require({k:row["operation"] for k,row in debit.items()}==
                    {"medic.first":"guide","bow.first":"bow","manual.first":"manual","tea.first":"herb"},
                    "unexpected payment identities")
            return dict(record=record,party=info,charges=debit)
    raise ValueError("missing party receipt")


def slots(a):
    """Use the native System menu, not recovery or synthetic DAT edits."""
    require(not a.out.is_relative_to(REPO) and not a.out.exists(),"private output required")
    a.out.mkdir(parents=True)
    raw=a.slot.read_bytes()
    tests={
        1:(["buyBow","wear"],{"bow.first":40},[ROOK]),
        2:(["recruit","lead"],{"medic.first":50},[MEDIC,ROOK]),
    }
    saves={}
    for i in (1,2,1,2):
        writing=i not in saves
        actions,expected,order=tests[i]
        source=a.slot if writing else saves[i]
        before=source.read_bytes()
        dest=a.out/(("save" if writing else "load")+str(i))
        steps=[dict(owner=ID,handler=k) for k in actions] if writing else []
        route=["--test-combat-inputs","--test-combat-seed",1,"--test-combat-normal",
               "--audio-backend","null","--test-seconds",a.timeout]
        if writing:
            route+=["--test-system-save-slot",i,"--test-system-save-scene",a.system_scene]
        stop="System saved slot="+str(i) if writing else "party proof="
        launch(a.exe,a.data,source,a.profile,dest,stop,timeout=a.timeout,route=route,
               env_extra={"PAL4_TEST_PARTY_UI":dump(steps).decode()})
        require(before==source.read_bytes()==(dest/"private/save/0.dat").read_bytes(),"changed source slot")
        log=(dest/"logs/runtime.log").read_text("utf8",errors="replace")
        proofs=re.findall(r"^party proof=(.+)$",log,re.M)
        require(len(proofs)==1 and log.count("party commit owner="+ID)==len(steps),"unexpected transaction")
        doc=json.loads(proofs[0])
        cash=int(re.search(r"layer base story=\d+ money=(\d+)",log).group(1))
        if not saves:original=cash
        require(cash==original and doc["balance"]==original-sum(expected.values()),"base money drift")
        require(doc["members"]==order and character(doc,ROOK)["equipment"]==
                ({"weapon":"frostbow"} if i==1 else {}),"cross-slot contamination")
        if writing:
            path=dest/f"private/save/{i}.dat"
            require(path.with_suffix(".png").is_file(),"System did not publish the slot thumbnail")
            report=archive(path,expected)
            (dest/"receipts.json").write_bytes(dump(report))
            saves[i]=path
    require(raw==a.slot.read_bytes(),"original slot changed")
    print("PASS independent numbered System saves with cold reload",*saves.values())


def main(a):
    require(not a.out.is_relative_to(REPO) and not a.out.exists(),"private output required")
    a.out.mkdir(parents=True)
    raw=a.slot.read_bytes()
    def play(name,path,actions=None):
        dest=a.out/name
        source=path.read_bytes()
        inputs=a.out/"inputs"
        inputs.mkdir(exist_ok=True)
        (inputs/"idle.txt").write_text("9000 0 0 0\n",encoding="ascii")
        (inputs/"walk.txt").write_text("scene M10\n-85 -70\n",encoding="ascii")
        route=["--route",inputs/"idle.txt","--route-waypoints",inputs/"walk.txt",
             "--test-route-camera-relative","--test-combat-inputs","--test-combat-seed",1,
             "--test-combat-normal","--test-combat-input-interval",3,"--audio-backend","null",
             "--test-seconds",a.timeout,"--test-position-scene","M10/1","--test-position",-85,-3,-70,
             "--test-loaded-story",61002,"--test-stop-story",61003,"--test-target-scene","M10/1",
             "--test-story-speed-10x","--test-combat-speed-10x"]
        steps=[dict(owner=ID,handler=k.lstrip("!"),ok=not k.startswith("!")) for k in actions or []]
        profile=a.profile if actions is not None else a.profile/"off"
        # Waypoint input can finish before the first idle chapter tick. Wait
        # for the base host to actually install before checking the off case.
        stop="party proof=" if actions is not None else "story rules installed before first script"
        launch(a.exe,a.data,path,profile,dest,stop,timeout=a.timeout,route=route,
               env_extra={"PAL4_PC_LIVE_WAYPOINTS":"1","PAL4_TEST_PARTY_UI":dump(steps).decode()})
        text=(dest/"logs/runtime.log").read_text("utf8",errors="replace")
        require(path.read_bytes()==source==(dest/"private/save/0.dat").read_bytes(),"the source DAT was rewritten")
        require(not any(x in text for x in ["party sync rejected","fatal=","NewGame stopped:"]),"player failed")
        base=int(re.search(r"layer base story=61002 money=(\d+)",text).group(1))
        if actions is None:
            require("party mounted" not in text and "party commit" not in text,"disabled package ran")
            return base,None,text
        match=re.findall(r"^party proof=(.+)$",text,re.M)
        require(len(match)==1,"missing proof")
        return base,json.loads(match[0]),text

    cash,doc,log=play("live",a.slot,["offers","!earlyTea","!returnGuest","lateTea","lateTea",
        "drink","!drink","buyBow","wear","removeBow","wear","buyBook","study","recruit","rest","returnGuest","lead"])
    validate(doc,cash)
    require(log.count("party commit owner="+ID)==12 and log.count("party request rejected:")==3,
            "wrong number of accepted UI receipts")
    path=a.out/"live/private/.resume/save/0.dat"
    report=archive(path)
    (a.out/"receipts.json").write_bytes(dump(report))
    original=hashlib.sha256(path.read_bytes()).hexdigest()
    for name,slot,actions in [("reload",path,["recruit","buyBow","lateTea","offers"]),
                              ("unplug",path,None),("fresh",a.slot,[]),("remount",path,[])]:
        base,doc,trace=play(name,slot,actions)
        require(cash==base and "party commit owner=" not in trace,"duplicate payment or mutated money")
        if name=="fresh":
            require(doc["members"]==[ROOK] and doc["balance"]==cash and not character(doc,ROOK)["skills"],
                    "stale session leaked into an unrelated DAT")
        elif doc:
            validate(doc,cash)
            require("party leader submitted id="+MEDIC+" model=103" in trace,"private leader not presented")
        if name=="unplug":require("party leader submitted" not in trace,"uninstalled leader was drawn")
    require(original==hashlib.sha256(path.read_bytes()).hexdigest() and a.slot.read_bytes()==raw,"replay mutated inputs")
    print("PASS real private market, base preservation, restore/disable/new/remount",original)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--audit",nargs="+",type=Path,help="read-only inspection of collected Caravan DAT files instead of launching")
    for key in ("exe","data","profile","slot","out"):
        parser.add_argument("--"+key,type=lambda p:Path(p).resolve())
    parser.add_argument("--timeout",type=int,default=180)
    parser.add_argument("--system-scene",help="write and reload two numbered saves at this town (e.g. Q04/CN11)")
    args=parser.parse_args()
    if args.audit:
        for path in args.audit:
            print(json.dumps({"path":str(path),**archive(path,"audit")},ensure_ascii=True,sort_keys=True))
    elif not all((args.exe,args.data,args.profile,args.slot,args.out)):
        parser.error("provide --audit FILE... or --exe --data --profile --slot --out")
    elif args.system_scene:slots(args)
    else:main(args)
