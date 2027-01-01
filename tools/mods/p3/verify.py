"""Join the independently produced P3 receipts. Never infer execution from SDK metadata."""
import argparse
import contextlib
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import zipfile

TOOLS=Path(__file__).resolve().parents[1]
TEST=TOOLS.parents[1]/"game/tests/mods"


def read(path):
    return json.loads(path.read_bytes())


def check(value, reason):
    if not value:
        raise ValueError(reason)


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream,"sha256").hexdigest()


def run(a):
    root=a.evidence
    proof=root/"android-proof"
    classic=read(proof/"official.json")
    base=classic["id"]
    archive=a.official/"library"/(base+".p4mod")
    check(classic["sha256"]==sha(archive),"official package digest")
    packages=read(a.catalog/"report.json")
    actual_lock=packages["clean"]["lockSha256"]
    expected=read(proof/"results.json")
    trust=read(proof/"trust.json")
    check(packages["installed"]==len(trust)==13 and packages["keys"]==len(set(trust.values()))==7
          and len(expected)==11 and packages["plans"]=={
              k:v["code"] if isinstance(v,dict) else v for k,v in expected.items()},"offline catalog")
    check(packages["signerConflictRejected"] and packages["plans"]["collision"]=="resource.choice" and
          packages["plans"]["default"]==packages["plans"]["classic"]==actual_lock,"manager plans")
    for name in ("official","observer","change"):
        for item in ("plan","rules"):
            outputs=[(a.device/f"{name}.{item}.{platform}").read_bytes().replace(b"\r\n",b"\n").strip()
                     for platform in ("pc","android")]
            check(outputs[0]==outputs[1] and outputs[0],"plan or behavior mismatch: "+name)
            if item=="rules":
                check(b"768 pairs, 1280 elemental steps" in outputs[0] and
                      b"override="+(b"1" if name=="change" else b"0") in outputs[0],"damage rules")
            elif name=="official":
                check(json.loads(outputs[0])["data"]["lockSha256"]==actual_lock,"ABI profile lock")
    check((a.device/"animation.pc").read_bytes().replace(b"\r\n",b"\n").strip()==(a.device/"animation.android").read_bytes().strip()
          and b"PASS signed UV factory" in (a.device/"animation.pc").read_bytes(),"UV decisions")
    with zipfile.ZipFile(a.apk) as apk:
        check(apk.read("assets/mods/packages/"+archive.name)==archive.read_bytes(),"packaged base")
    for runner,labels in [("ModEngineContract",["real_engine_slot"]),("ModIndexContract",["index"]),
                          ("ModTrialRunner",["contract","parity","p3_base","p0","p2","streams","engine_preflight","engine_slots_preflight"])]:
        lines=(a.suite/(runner+".log")).read_text(encoding="utf-8-sig").splitlines()
        check("INSTRUMENTATION_CODE: -1" in lines and
              all("INSTRUMENTATION_RESULT: "+key+"=PASS" in lines for key in labels),runner)
        if runner=="ModEngineContract":
            check("INSTRUMENTATION_RESULT: lock="+actual_lock in lines,"engine did not verify the same lock")
    log=(a.suite/"session-host.log").read_text(encoding="utf-8-sig")
    check(log.count("host status=disabled lock="+actual_lock+" packages=1")>=2 and
          log.count("engine.probe.ready package=org.pal4.port.vkmods.slot lock="+actual_lock)>=2 and
          "engine.probe.failed:" in log and "engine.play.failed:" in log,"Android engine handoff")
    managed=read(a.manager/"result.json")
    check(managed["official"]==managed["restored"] and managed["widget"]=="PASS" and
          managed["official"]["lock"]==actual_lock,"engine rollback")
    game=read(a.game/"evidence.json")
    check(game["lock"]==actual_lock and game["handoff"]["returncode"]==0 and
          any(line.startswith("layer base story=") for line in game["chapter"]) and
          game["handoff"]["engineSlot"]==managed["official"]["slot"] and
          game["handoff"]["planned"]==managed["official"]["planned"] and
          Path(game["handoff"]["privateBranch"]).name==managed["official"]["branch"],"managed chapter")
    check(sha(a.manager/"launcher/pal4-windows-vulkan.exe")==managed["vk"],"managed launcher identity")
    layers=read(root/"layer-hot/evidence.json")["transitions"]
    check([item["generation"] for item in layers]==[2,3,4,4,5,6] and
          [item.get("attack") for item in layers]==[0,0,50,None,0,50] and
          layers[3]["rejected"]=="chapter.restart","layer hot detach/restore")
    world=read(a.world/"world.json")
    paths=[world[name] for name in ("first","grid","detached","restored")]
    check(world["rollback"]=="PASS" and world["final"]["layers"]>0 and world["frames"]>0 and
          world["final"]["view"]["enemyHp"]==0 and world["final"]["view"]["mode"]=="won" and
          {item["slot"] for item in paths}=={managed["official"]["slot"]} and
          len({item["branch"] for item in paths})==4 and world["first"]["lock"]==actual_lock and
          world["grid"]["lock"]==world["restored"]["lock"]==expected["world"] and
          world["detached"]["lock"]!=expected["world"],"managed world")
    gpu=read(a.render/"evidence.json")
    for name in ("global","global-low"):
        for phase in ("cold","reopen"):
            view=gpu[name][phase]
            effect=view["global"]
            check(view["verified"] and effect["installedKey"]==effect["expectedKey"] and
                  effect["pixels"]>0 and view["images"]==gpu[name]["cold"]["images"],"global renderer")
    check(gpu["required"]["returncode"] and gpu["required"]["diagnostic"]=="module.required","capability")
    native=read(a.mcp/"native/agent/result.json")
    check(not native["applied"]["engineRestarted"] and
          native["rejected"]["rollback"]=={"runtime":"unchanged","sources":"restored"} and
          native["audit"]["semanticAvailable"] and
          native["audit"]["semanticComplete"] and
          native["audit"]["surface"]==sha(root/"w/functions.json") and
          any(item["count"]>0 for item in native["audit"]["live"]["hits"].values()),"live MCP")
    receipts=[read(root/case/"receipt.json") for case in ("native","cold","hot")]
    check(receipts[0]["samples"]==33 and receipts[0]["player_hp"]==receipts[1]["player_hp"],"stock trace")
    for row,hp in zip(receipts,[176,176,172]):
        check(row["status"]=="verified" and row["player_hp"]==dict(
              scene_before_combat=197,battle_final_players=hp,scene_after_combat=hp),"M01")
    p2=json.loads(subprocess.check_output([sys.executable,"-B",TEST/"verify_p2.py",root,
                                           root/"fixture","--layer-branches"]))
    sys.path.insert(0,str(TEST))
    import p3_services
    with contextlib.redirect_stdout(sys.stderr):
        p3_services.verify((a.device/"services.jsonl").read_bytes())
    print(json.dumps(dict(official=classic,lock=actual_lock,apk=sha(a.apk),catalog=sha(root/"w/functions.json"),
                          pc=managed["vk"],p2=p2,worldFrames=world["frames"],engineSlot="PASS",
                          nativeHits=native["audit"]["live"]["hits"],verified=True),indent=2))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for param in ("evidence","official","catalog","device","apk","suite","manager","game","world","render","mcp"):
        p.add_argument("--"+param,type=Path,required=True)
    run(p.parse_args())
