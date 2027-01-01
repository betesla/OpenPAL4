"""Isolated PC proof: real field, fight, cold DAT and projected chapter state."""
from pathlib import Path
import argparse, hashlib, json, os, re, shutil, subprocess, sys, time
MODS=Path(__file__).resolve().parents[2]
ROOT=MODS.parents[1]
sys.path.insert(0,str(MODS/"combat"))
from live import displays

def sha(p):return hashlib.file_digest(p.open("rb"),"sha256").hexdigest()
def require(ok,msg):
    if not ok:raise RuntimeError(msg)

def play(a):
    if a.seal:
        files=json.loads((a.seal/"seal.json").read_bytes())["files"]
        for p in (a.exe,a.exe.with_name("pal4_combat_host.dll")):
            require(sha(p)==files["windows/"+p.name]["sha256"],"sealed player mismatch")
    lab=a.out.resolve()
    require(not lab.is_relative_to(ROOT),"use an external lab")
    lab.mkdir(parents=True,exist_ok=False)
    private=lab/"private"
    slot=private/"save/0.dat"
    slot.parent.mkdir(parents=True)
    logs=lab/"logs";logs.mkdir()
    source=sha(a.slot);shutil.copyfile(a.slot,slot)
    seed=getattr(a,"combat_seed",1)
    require(1<=seed<=65535,"invalid private combat seed")
    cmd=[a.exe,"--hidden","--data",a.data,"--logs",logs,"--save-root",private,"--load-slot",0,
         "--test-game-seed",1,"--route",ROOT/"game/tests/routes/vk_story_fixtures/opening_inputs.txt",
         "--route-waypoints",MODS/"combat/m01-field.txt","--test-route-camera-relative","--test-combat-inputs",
         "--test-combat-seed",seed,"--test-combat-normal","--test-combat-input-interval",3,
         "--audio-backend","null","--test-seconds",135,"--width",800,"--height",450,
         "--test-loaded-story",10600,
         *([] if getattr(a,"normal_clock",False) else ["--test-story-speed-10x","--test-combat-speed-10x"]),
         *([] if not a.frames else ["--test-combat-post-frames",a.frames])]
    if getattr(a,"attack_pointer",False):cmd.append("--test-combat-pointer")
    compact=getattr(a,"trace_only",False)
    if compact:
        require(a.frames==0, "trace only requires --frames 0")
        cmd.append("--test-combat-trace-only")
    stunt=getattr(a,"opening_stunt",None)
    casts=getattr(a,"stunt_casts",1)
    require(1<=casts<=8 and (stunt or casts==1),"cast count requires opening stunt")
    if stunt:
        require(not getattr(a,"attack_pointer",False) and len(stunt)==2 and all(0<n<=65535 for n in stunt),
                "invalid opening strategy")
        cmd.extend(["--test-combat-first-command","4","--test-combat-stunt-actor",str(stunt[0]),
                    "--test-combat-stunt-record",str(stunt[1])])
        if casts>1:cmd.extend(["--test-combat-stunt-casts",str(casts)])
    normal=getattr(a,"normal_clock",False)
    if normal:cmd[cmd.index("--test-seconds")+1]=300
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_","VK_","SDL_"))}
    env.update(__COMPAT_LAYER="HIGHDPIAWARE",PAL4_TEST_DISPLAY="1",PAL4_MOD_ROOT=str(a.profile.resolve()),
               PAL4_MOD_LOG=str(lab/"hits.jsonl"))
    if not a.inspect:env["PAL4_TEST_CHECKPOINT_VICTORY"]="1"
    if a.catalog:env["PAL4_TEST_PARTY_UI"]="[]"
    displays_now=displays()
    cmd=list(map(str,cmd))
    (lab/"launch.json").write_text(json.dumps(cmd,ensure_ascii=False),encoding="utf8")
    trace=logs/"runtime.log"
    def log():return trace.read_text("utf8",errors="replace") if trace.exists() else ""
    with (lab/"stdout.txt").open("wb") as o,(lab/"stderr.txt").open("wb") as e:
        proc=subprocess.Popen(cmd,env=env,stdout=o,stderr=e)
        budget=355 if normal else 195
        deadline=time.monotonic()+budget
        try:
            if a.inspect:
                while proc.poll() is None and time.monotonic()<deadline:
                    if a.inspect in log():break
                    time.sleep(.15)
                require(a.inspect in log(),"missing reload marker "+a.inspect)
            else:
                status=proc.wait(timeout=budget)
                if status:
                    if "PALIV_COMBAT -> PALIV_GAME_OVER" in log():
                        raise RuntimeError(f"game over, expected victory (exit={status})")
                    raise RuntimeError(f"fight exited abnormally (exit={status})")
        finally:
            if proc.poll() is None:proc.terminate();proc.wait(timeout=20)
    report=log()
    display=next((s for s in report.splitlines() if "test_display " in s),"")
    require("desktop=3840x2160" in display and "saved_display_restore=skipped" in display,"test display")
    require(not any(s in report for s in ("fatal=","SAVE_LAYER_SUSPENDED","world.spawn error=","party sync rejected","mods disabled")),"runtime error")
    require(source==sha(slot)==sha(a.slot),"source changed")
    receipt=dict(source=source,combatSeed=seed,exe=sha(a.exe),display=display,monitors=displays_now,profile=json.loads((a.profile/"profile.json").read_bytes()),
        trace=[s for s in report.splitlines() if any(t in s for t in ("rules.","world.spawn","battle.framework","layer base story=","party proof=","party item consumed"))])
    if compact:
        require(not any(logs.glob("combat-stage-*.bmp")),"unexpected combat screenshots")
        receipt["traceOnly"]=True
    selected=private
    lock=json.loads((a.profile/"profile.lock").read_bytes())
    if "saveBranch" in lock and "saveRouter" not in lock:
        branch=lock["saveBranch"]
        require(re.fullmatch("[0-9a-f]{64}",branch),"invalid branch digest")
        selected=private/".pal4-profiles"/branch
        receipt["branchSource"]=sha(selected/"save/0.dat")
        require(receipt["branchSource"]==source,"branch did not preserve the source DAT")
        require(not (private/"save/31.dat").exists(),"branch wrote a stock checkpoint")
    if not a.inspect:
        rows=list(map(json.loads,(logs/"combat-inputs.jsonl").read_bytes().splitlines()))
        if getattr(a,"attack_pointer",False):
            require(any(r.get("event")=="attack_pointer" for r in rows),"missing pointer command")
            require(not any(r.get("event")=="combat_healing_selector" for r in rows),"unexpected heal command")
        if stunt:
            require([[e["actor"],e["stunt"]] for e in rows if e.get("event")=="requested_stunt_confirm"]==[list(stunt)]*casts,
                    "missing native stunt command")
            receipt["openingStunt"]=list(stunt)
            if casts>1:receipt["stuntCasts"]=casts
        receipt["before"],=[r for r in rows if r.get("event")=="scene_before_combat"]
        receipt["after"],=[r for r in rows if r.get("event")=="scene_after_combat"]
        receipt["enemies"]=[[x["record_id"],x["hp"]] for x in next(r["actors"] for r in rows if r.get("actors")) if not x["player"]]
        require(any(r.get("observation")=="scene_return" for r in rows) and [r["result"] for r in rows if r.get("event")=="end_sequence"]==[1],"expected single victory")
        if (selected/"save/31.dat").exists():receipt["checkpoint"]=sha(selected/"save/31.dat")
    (lab/"receipt.json").write_text(json.dumps(receipt,indent=2,ensure_ascii=False),"utf8")
    print(*receipt["trace"][-12:],sep="\n")
    if "after" in receipt:print(receipt["enemies"],receipt["after"],receipt.get("checkpoint"))
    if a.require_save:require("checkpoint" in receipt,"victory checkpoint not written")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("profile","exe","slot","data","out","seal"):p.add_argument("--"+k,required=k!="seal",type=Path)
    p.add_argument("--combat-seed",type=int,default=1)
    p.add_argument("--opening-stunt",nargs=2,type=int,metavar=("ACTOR","RECORD"))
    p.add_argument("--stunt-casts",type=int,choices=range(1,9),default=1)
    p.add_argument("--attack-pointer",action="store_true")
    p.add_argument("--frames",type=int,default=8)
    p.add_argument("--trace-only",action="store_true",help="skip intermediate battle BMPs; requires --frames 0")
    p.add_argument("--normal-clock",action="store_true",help="match the non-accelerated Android simulation")
    p.add_argument("--inspect")
    p.add_argument("--require-save",action="store_true")
    p.add_argument("--catalog",action="store_true")
    play(p.parse_args())
