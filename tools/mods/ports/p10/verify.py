"""Strict proof over signed profiles, observed scenes, actual P4LAY001 records and Android traces."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import tempfile
import re
import sys
import subprocess
import zipfile
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parents[3]/"game/tests/mods"))
from layer_receipts import audit, Reader, require

def read(p):return json.loads(p.read_bytes())
def sha(p):return hashlib.file_digest(p.open("rb"),"sha256").hexdigest()
def decode(path):
    data=path.read_bytes()
    outer=audit(data)
    r=Reader(data)
    r.take(8)
    for _ in range(5):r.text()
    r.blob(64<<20);r.blob(1<<20);r.blob(64<<10)
    def body(r):
        kind,version=r.text(),r.word()
        for _ in range(r.count(64)):r.text()
        return kind,version,r.checked()
    result={}
    for _ in range(r.count()):
        owner,author=r.text(),r.text()
        kind,version,blob=body(r)
        require(kind=="pal4.records:1" and version==1,"unexpected directory")
        sub=Reader(blob)
        require(sub.take(8)==b"P4REC001","record schema")
        for _ in range(sub.count()):
            space,instance=sub.text(),sub.text()
            kind,version,blob=body(sub)
            require(version==1 and instance=="default","unexpected instance")
            if space=="party":
                party=Reader(blob)
                require(party.text()=="P4PTY001","party version")
                raw=json.loads(bytes(party.blob(1<<20)))
                require(raw["owner"]==owner and raw["author"]==author,"party owner")
            else:raw=json.loads(bytes(blob))
            result[owner,space]=raw
        sub.finish()
    return result,outer["baseSha256"]

def standalone(frozen,base,clang):
    """Rebuild the exact packages outside the checkout with only the sealed author tools."""
    result={}
    with tempfile.TemporaryDirectory(prefix="p10-author-") as temp:
        folder=Path(temp)
        with zipfile.ZipFile(frozen/"author/sdk.zip") as archive:
            archive.extractall(folder)
        env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PYTHON","NODE_","PAL4_"))}
        env["NODE_PATH"]=str(folder/"vendor/node_modules")
        env["PYTHONUTF8"]="1"
        for case in ("field","merit","snapshotTS","snapshotWasm"):
            if case.startswith("snapshot"):
                source=base/"roster"/case/"tactics"
                key=base/"roster/test-only.pem"
                original=source.parent/"library/probe.tactics.p4mod"
            else:
                source=base/"rules/src"/("lab."+case)
                key=base/"local.pem"
                original=base/"rules"/("lab."+case+".p4mod")
            project=folder/case
            shutil.copytree(source,project)
            output=folder/(case+".p4mod")
            cmd=[sys.executable,"-B",folder/"tools/build.py",project,output,"--key",key,
                 "--host",frozen/"windows/pal4_mod.exe"]
            if case=="snapshotWasm":cmd.extend(("--clang",clang))
            proc=subprocess.run(cmd,env=env,cwd=folder,capture_output=True,timeout=120)
            require(not proc.returncode,(proc.stderr or proc.stdout)[:512])
            require(original.read_bytes()==output.read_bytes(),case+" standalone SDK package drift")
            result[case]=sha(output)
    return result

def check(a):
    base=a.root/a.suite
    lab=a.lab/a.suite
    frozen=a.root/"frozen"
    subprocess.run([sys.executable,"-B",HERE.parent/"p8/freeze.py","verify","--out",frozen],check=True)
    files=read(frozen/"seal.json")["files"]
    engine=files["windows/pal4-windows-vulkan.exe"]["sha256"]
    sdk=read(frozen/"author/compatibility.json")
    require(sdk["complete"] and not sdk["failed"] and not sdk["changed"],"incomplete source coverage")
    for key in ("lostFrameFingerprints","retired","lostReplace","removed","declaredResultChanged"):
        require(not sdk["migration"][key],"P9 SDK regression "+key)
    with zipfile.ZipFile(frozen/"author/sdk.zip") as archive:
        require("samples/ports/p10/gameplay.d.ts" in archive.namelist(),"missing P10 SDK")
    def log(case):return (lab/case/"logs/runtime.log").read_text("utf8","replace")
    def receipt(case):
        row=read(lab/case/"receipt.json")
        require(row["exe"]==engine and "desktop=3840x2160" in row["display"] and "saved_display_restore=skipped" in row["display"],case+" player")
        return row
    control=receipt("roster/classic")
    baseline=control["slot"]
    require(control["sceneReturn"] and control["outcomes"]==[1],"baseline")
    def end(case):
        events=lab/case/"logs/combat-inputs.jsonl"
        scene,=[e for e in map(json.loads,events.read_bytes().splitlines()) if e.get("event")=="scene_after_combat"]
        return scene
    original=end("roster/classic")
    require(original["players"][0]["experience"]==120 and original["money"]==80,"baseline changed")
    evidence={"control":{"slot":baseline,"after":original},"sdk":files["author/sdk.zip"]["sha256"],
              "apk":files["android/base.apk"]["sha256"],"compatibility":{"translationUnits":sdk["translationUnits"],
              "active":sdk["sdk"]["active"],"replace":sdk["sdk"]["replace"]}}
    if a.clang:evidence["standalone"]=standalone(frozen.resolve(),base.resolve(),a.clang.resolve())
    if a.previous:
        prior=read(a.previous/"receipt.json")
        old=a.previous/"logs/combat-inputs.jsonl"
        current=lab/"roster/classic/logs/combat-inputs.jsonl"
        require(prior["exe"]!=engine and prior["outcomes"]==[1] and prior["sceneReturn"] and
                all(prior[k]==control[k] for k in ("slot","lock","stage","native")),"wrong historical control")
        require(old.read_bytes()==current.read_bytes(),"stock combat trace changed")
        evidence["control"].update(previousPlayer=prior["exe"],lock=prior["lock"],
            identicalTrace=sha(old),events=len(old.read_bytes().splitlines()))
    decisions={}
    for case in ("six","snapshotTS","snapshotWasm","snapshotBad"):
        k="roster/"+case
        r=receipt(k)
        require(r["slot"]==baseline and r["stage"]==6 and r["sceneReturn"] and r["outcomes"]==[1],case)
        if case=="six":
            require(r["native"][-1] in r["control"] and r["turns"][str(r["native"][-1])]>0,"sixth player")
        else:
            require(len(read(base/k/"snapshot-service.json"))==7,"missing guest calls")
            txt=log(k)
            if case=="snapshotBad":
                require("rollback invalid battle command or target" in txt and "battle.framework commit" not in txt,"invalid target committed")
            else:
                require(all(marker in txt for marker in ("apply.brand ","stack.brand ","hp.brand ","dispel.brand ",
                        "units=8 ","battle.framework commit turns=11 rating=1 result=1")),"state transition")
                decisions[case]=[x for x in r["decisions"] if x.startswith("battle.framework ")]
                require(sum("snapshot turn=" in x for x in decisions[case])==11,"incomplete decision trace")
        evidence[case]=r["lock"]
    require(read(base/"roster/snapshotTS/snapshot-service.json")==read(base/"roster/snapshotWasm/snapshot-service.json"),"different AI")
    require(decisions["snapshotTS"]==decisions["snapshotWasm"],"in-game AI traces differ")
    evidence["ai"]={"units":8,"turns":11,"matchingEvents":len(decisions["snapshotTS"]),"invalidRollback":True}
    for error in ("conflict","invalid"):
        bad=base/"db"/error
        require(read(bad/"result.json")["error"]["code"]=="database."+error,error)
    require((base/"db/on/profile.lock").read_bytes()==(base/"db/negative.lock").read_bytes(),"previous lock corrupted")
    for case,hp in (("clones",42),("combined",17),("spawns",17),("managed",30),("rollback",17)):
        r=receipt(case);s=log(case)
        require(r["source"]==baseline and r["enemies"]==[[2501,hp]]*2,case+" encounter")
        if case=="rollback":
            require("rules.reward rollback" in s and "rules.reward commit" not in s and not r.get("checkpoint"),"private transaction was not rolled back")
            require(r["after"]==original,"bad extension changed base settlement")
            evidence["rollback"]={"nativeUnchanged":True,"privateCommitted":False}
            continue
        path=lab/case/"private/save/31.dat"
        require(r["checkpoint"]==sha(path) and s.count("rules.reward commit")==1,"missing or repeated award")
        layers,baseHash=decode(path)
        evidence[case]={"archive":sha(path),"base":baseHash,"records":sorted([list(k) for k in layers])}
        # Scene remount (e.g. a spawn changes) and in-place return both recompute after commit.
        committed=next(i for i,x in enumerate(r["trace"]) if "rules.reward commit " in x)
        settlement=next((x for x in r["trace"][committed+1:] if re.match(r"rules\.reward (return|mount) baseXP=",x)),None)
        require(settlement is not None,case+" missing post-commit projection")
        evidence[case].update(enemies=r["enemies"],settlement=settlement)
        if case=="clones":
            require("baseXP=120 xp=130 baseMoney=80 money=80" in settlement,"increment not separated")
            require(len(layers["example.dbreward","awards"])==1,"missing db receipt")
            continue
        rows=layers["lab.merit","awards"]
        require(len(rows)==1,case+" repeated grant")
        ticket,row=next(iter(rows.items()))
        party=layers["lab.merit","party"]
        amount=1 if case=="managed" else 2
        require(row["change"]["items"]=={"seed":amount} and party["content"]["grants"]=={ticket:{"seed":amount}},case+" grant integrity")
        if case=="managed":
            require("mode=managed rating=1" in s and "baseXP=90 xp=93 baseMoney=60 money=67" in settlement,"wrong managed handoff")
            require(r["after"]["players"][0]["experience"]==90 and r["after"]["money"]==60,"temporary growth leak")
        else:
            arow=layers["lab.field","awards"][ticket]
            require(arow["base"]==row["base"]=={"money":20,"xp":{"1001":30}} and arow["change"]["experience"]==32,"inconsistent award sources")
            require("baseXP=120 xp=189 baseMoney=80 money=92 level=3 bonus=9,6,7" in settlement,"derived stats")
            if case=="combined":require(r["after"]==original,"native player or drops changed")
            else:
                name=re.search(r"world.spawn.staged [^\n]* name=(\w+)",s).group(1)
                require("field encounter monster="+name+" " in s and "world.spawn.defeated" in s,"spawn not engaged")
                deadline=layers["p10.world_probe","spawns"]["probe"]
                for label,visible in (("cold",0),("warm",1)):
                    require(receipt(label)["source"]==r["checkpoint"] and f"desired={visible} timer={deadline}" in log(label),label+" timer")
                require(deadline>0 and "id=probe visible=0" in log("cold") and
                        "visible=1 desired=1 timer="+str(deadline) in log("warm"),"spawn transition")
                evidence[case].update(instance=name,deadline=deadline,coldVisible=False,warmVisible=True)
                require(receipt("worldOff")["source"]==r["checkpoint"] and "world.spawn.staged" not in log("worldOff") and
                        "money=80 experience=120" in log("worldOff"),"world removal")
    for case,xp,money in (("off",120,80),("flat",152,80),("rate",138,92),("both",189,92)):
        r=receipt(case)
        require(r["source"]==evidence["combined"]["archive"],"not the same cold slot")
        txt=log(case)
        if case=="off":require("money=80 experience=120" in txt and "rules.reward" not in txt,"base after unplug")
        else:require(f"baseXP=120 xp={xp} baseMoney=80 money={money}" in txt,"bad remount "+case)
        if case in ("rate","both"):
            proof=json.loads(next(line.split("party proof=")[1] for line in txt.splitlines() if "party proof=" in line))
            require(proof["balance"]==92 and proof["offers"][0]["owned"]==2,"private inventory reissued")
        evidence[case]=dict(xp=xp,money=money)
    doses=[]
    for name in ("fight","unequipped"):
        t=log("content/"+name)
        hits=re.findall(r"party item consumed owner=demo\.forge sku=tea target=player:1001 .*?attack=(\d+)->(\d+) defense=(\d+)->(\d+) speed=(\d+)->(\d+)",t)
        require(len(hits)==1 and "battle.framework commit" in t,"battle inventory")
        nums=list(map(int,hits[0]));doses.append(nums[::2])
        require([nums[i+1]-nums[i] for i in (0,2,4)]==[90,25,5],"consumable")
    require([x-y for x,y in zip(*doses)]==[23,11,6],"gear effects")
    require(read(lab/"content/archive.json")["ledger"]=={"ore.first":-20,"ore.resale":3},"economy")
    evidence["content"]=dict(equipped=doses[0],unequipped=doses[1],gear=[x-y for x,y in zip(*doses)],
                             dose=[90,25,5],ledger=read(lab/"content/archive.json")["ledger"])
    if a.android:
        results=read(a.android)
        profiles={k:v for k,v in results.items() if k.startswith(a.suite+"/")}
        require(len(profiles)==19 and len(results)-len(profiles)==11,"Android proof incomplete")
        for name,row in profiles.items():
            if name.endswith(("/conflict","/invalid")):
                require(row==read(a.root/name/"result.json")["error"],"negative parity")
            else:
                token=row["lock"] if isinstance(row,dict) else row
                path=a.root/name
                cmd=[frozen/"windows/pal4_mod.exe","plan",path/"library",path/"trust.json",path/"profile.json"]
                require(token==json.loads(subprocess.check_output(cmd))["data"]["lockSha256"],name)
        evidence["android"]=dict(cases=len(profiles),suites=len(results)-len(profiles),checks=sha(a.android),
                                   structuredReplies=sum(len(v.get("responses",[])) for v in profiles.values() if isinstance(v,dict)))
    evidence["player"]=engine;evidence["seal"]=sha(frozen/"seal.json")
    a.output.write_text(json.dumps(evidence,indent=2,ensure_ascii=False),"utf8")
    print("PASS baseline, six actors, TS/Wasm, veto, conflict, projected growth, signed cold archives, spawns, craft, consumables, Android:",bool(a.android))

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("root","lab","output","android"):p.add_argument("--"+k,required=k!="android",type=Path)
    p.add_argument("--clang",type=Path,help="also reproduce packages with the offline SDK and wasm32 compiler")
    p.add_argument("--previous",type=Path,help="previous frozen classic receipt and logs directory")
    p.add_argument("--suite",default="release")
    check(p.parse_args())
