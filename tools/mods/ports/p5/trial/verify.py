"""Observe a real player route through a stack-bound trial and back to the original script."""
import argparse
import hashlib
import json
import shutil
import zlib
import struct
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parents[2]/"story"))
from voyage import launch,REPO

WINE="632281bdcaa2a6f8872d86cb338a6df74f4927f03fc687be2dfaee042ce81bc6"
PARTIAL="5f03b53a1e36188eea7a7baa05c787c4afcc96ac1012af18a394cedf599abfc5"


def check(ok,reason):
    if not ok:
        raise RuntimeError(reason)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read_anchor(path):
    data=path.read_bytes()
    check(data.startswith(b"P4LAY001") and zlib.crc32(data[:-4])==int.from_bytes(data[-4:],"little"),"bad checkpoint")
    pos=8
    def word():
        nonlocal pos
        value=struct.unpack_from("<I",data,pos)[0]
        pos+=4
        return value
    def blob():
        nonlocal pos
        n=word()
        pos+=n
        check(pos<=len(data)-4,"bad length")
        return data[pos-n:pos]
    world,lineage,head,parent,lock,base,preview,runtime=(blob() for _ in range(8))
    check(world==b"pal4.base" and lineage and head,"missing branch metadata")
    checkpoint=None
    for _ in range(word()):
        owner,author,baseline,schema=blob(),blob(),blob(),word()
        for _ in range(word()):
            blob()
        payload=blob()
        check(zlib.crc32(payload)==word(),"bad layer checksum")
        if owner==b"local.dream.node":
            check(bool(author) and baseline==b"story-node:1" and schema==1,"invalid layer owner/schema")
            checkpoint=json.loads(payload)["story/nodes/trial"]
    check(pos==len(data)-4 and checkpoint and checkpoint["label"] in ("threshold","cleared"),"missing declaration")
    return base,checkpoint


def wine_route(a):
    # wineIsAll is an interactive EVF, not a walk-through volume. A zero
    # distance waypoint stops at the rim without pushing into its collision.
    folder=a.output/"inputs"
    folder.mkdir()
    (folder/"idle.txt").write_text("9000 0 0 0\n",encoding="ascii")
    (folder/"walk.txt").write_text(f"scene M10\n{a.at[0]} {a.at[2]}\n",encoding="ascii")
    return ["--route",folder/"idle.txt","--route-waypoints",folder/"walk.txt",
            "--test-route-camera-relative","--test-combat-inputs","--test-combat-seed",1,
            "--test-combat-normal","--test-combat-input-interval",3,"--audio-backend",a.audio,
            "--test-seconds",a.timeout,"--test-position-scene","M10/1","--test-position",*a.at,
            "--test-loaded-story",61002,*(["--test-field-event","func7002"] if a.partial else
                                         ["--test-stop-story",61003,"--test-target-scene","M10/1"]),
            "--test-story-speed-10x","--test-combat-speed-10x",
            *(["--test-combat-low-monster-hp","--test-combat-restore-health"] if a.expire else [])]


def press_wine_space(a,game,done):
    # Imported M10 saves bypass the opening input plan. Only send Space
    # to the hidden SDL window belonging to this exact private launch.
    import ctypes as c
    from ctypes import wintypes as w
    import psutil
    user=c.WinDLL("user32",use_last_error=True)
    enum_type=c.WINFUNCTYPE(w.BOOL,w.HWND,w.LPARAM)
    user.EnumWindows.argtypes=[enum_type,w.LPARAM]
    user.GetWindowThreadProcessId.argtypes=[w.HWND,c.POINTER(w.DWORD)]
    user.GetClassNameW.argtypes=[w.HWND,w.LPWSTR,c.c_int]
    user.PostMessageW.argtypes=[w.HWND,w.UINT,w.WPARAM,w.LPARAM]
    user.IsWindowVisible.argtypes=[w.HWND]
    logs=game/"logs"
    runtime=logs/"runtime.log"
    marker="live waypoint input finished boundary=waypoint_input_completed"
    while not done.wait(.1):
        # live_free_field can report arrival before the cold scene's root
        # script is idle. Do not steal that first idle tick from the host.
        log=runtime.read_text("utf8",errors="replace") if runtime.is_file() else ""
        if marker in log and (a.early or "story rules installed before first script" in log):
            break
    else:
        return
    children=[]
    for child in psutil.Process().children():
        try:
            args=child.cmdline()
            if "--hidden" in args and str(logs) in args and Path(child.exe()).samefile(a.exe):
                children.append(child)
        except psutil.NoSuchProcess:
            pass
    check(len(children)==1,"Expected one private player process")
    player=children[0]
    handles=[]
    @enum_type
    def inspect(hwnd,_):
        pid=w.DWORD()
        user.GetWindowThreadProcessId(hwnd,c.byref(pid))
        if pid.value==player.pid and not user.IsWindowVisible(hwnd):
            cls=c.create_unicode_buffer(128)
            user.GetClassNameW(hwnd,cls,len(cls))
            if cls.value.startswith("SDL_app"):
                handles.append(hwnd)
        return True
    user.EnumWindows(inspect,0)
    check(len(handles)==1,"Expected one hidden SDL_app window")
    if a.expire:
        # Do not send Space or move into the pool. Wait for the original
        # countdown to take control before enabling automatic dialogue.
        while not done.wait(.1):
            log=runtime.read_text("utf8",errors="replace")
            timer="game call 203 story 61002 i:6 s:66756e6332303034"
            if timer in log and "game call 74 story 61002" in log.split(timer,1)[1]:
                break
        else:
            return
    for attempt in range(0 if a.expire else 4):
        if done.wait(.4):
            return
        log=runtime.read_text("utf8",errors="replace")
        if "game call 190 story 61002" in log or "func7002" in log[log.index(marker):]:
            break
        check(player.is_running(),"Player exited before Space")
        for msg,bits in ((0x100,0),(0x101,0xc0000000)):
            check(user.PostMessageW(handles[0],msg,0x20,bits|0x390001),"Space input rejected")
        print("M10 Space",player.pid,attempt+1,flush=True)
    # Keep a real route alive for automatic dialogue presses while the
    # script owns control, including after returning from the battle.
    tmp=logs/"resume.tmp"
    tmp.write_text("scene M10\n0 0\n",encoding="ascii")
    tmp.replace(logs/"live-waypoints.txt")
    # The combat benchmark terminates immediately on a loss. A route that
    # needs to see the following script tick can drive the same hidden
    # window with the normal attack / confirm keys instead of that benchmark.
    if getattr(a,"manual_battle",False):
        turn=0
        while player.is_running() and not done.wait(.28):
            log=runtime.read_text("utf8",errors="replace")
            if "content encounter released" in log:break
            if "content encounter mounted" not in log:continue
            key,scan=((0x31,2),(13,28))[turn%2]
            turn+=1
            for msg,bits in ((0x100,0),(0x101,0xc0000000)):
                target=w.DWORD()
                user.GetWindowThreadProcessId(handles[0],c.byref(target))
                if target.value!=player.pid or user.IsWindowVisible(handles[0]):return
                check(user.PostMessageW(handles[0],msg,key,bits|(scan<<16)|1),"combat input rejected")
        print("Hidden battle inputs",turn,flush=True)
    # Crossing to another area retires the live field route. A longer replay
    # can explicitly keep advancing the original post-battle dialogue there.
    if getattr(a,"until",None)=="fortune":
        while not done.wait(.65) and player.is_running():
            log=runtime.read_text("utf8",errors="replace")
            if "game call 75 story 61003" not in log or "story 61005" in log:
                continue
            pid=w.DWORD()
            user.GetWindowThreadProcessId(handles[0],c.byref(pid))
            if pid.value!=player.pid or user.IsWindowVisible(handles[0]):
                return
            for msg,bits in ((0x100,0),(0x101,0xc0000000)):
                if not user.PostMessageW(handles[0],msg,0x20,bits|0x390001):
                    return


def verify(a):
    check(not a.output.is_relative_to(REPO),"Use a new external output")
    src=sha(a.slot)
    wine=a.mode=="wine"
    restoring=a.resume
    original=hashlib.sha256(read_anchor(a.slot)[0]).hexdigest() if restoring else src
    check(not wine or original==(PARTIAL if a.partial or a.expire else WINE),"Expected the verified M10 slot")
    if a.expire:
        check(wine and not (a.checkpoint or restoring or a.partial or a.early),"use a clean M10 timer input")
        # This exact legacy slot has a saved timer of 2156 seconds. Change
        # only that field in a disposable copy, not the game or the input.
        private=bytearray(a.slot.read_bytes())
        check(struct.unpack_from("<I",private,1762)==(2156,),"timer baseline changed")
        struct.pack_into("<I",private,1762,6)
        timed=a.output/"timer.dat"
    profile=a.unplug or a.profile or a.packages/a.mode
    game=a.output/"game"
    stop="test story target reached story=61003 scene=M10/1" if wine else "game call 291 story 10600"
    if a.partial:
        check(wine and not a.resume and not a.checkpoint,"partial hand-in requires a clean wine route")
        stop="test field event returned function=func7002"
    anchor=a.output/"anchor"
    if a.checkpoint:
        check(not restoring and a.mode!="missing","cannot capture on a resume or a failure run")
        stop="story checkpoint published=21"
    if not a.read:
        a.output.mkdir(parents=True,exist_ok=False)
        if a.expire:
            timed.write_bytes(private)
        env={}
        if a.checkpoint:
            (anchor/"save").mkdir(parents=True)
            shutil.copyfile(a.slot,anchor/"save/0.dat")
            if a.slot.with_suffix(".png").exists():
                shutil.copyfile(a.slot.with_suffix(".png"),anchor/"save/0.png")
            env["PAL4_TEST_STORY_ANCHOR"]=str(anchor)
        if wine:
            from concurrent.futures import ThreadPoolExecutor
            from threading import Event
            env["PAL4_PC_LIVE_WAYPOINTS"]="1"
            done=Event()
            with ThreadPoolExecutor(max_workers=1) as pool:
                task=pool.submit(press_wine_space,a,game,done)
                task.add_done_callback(lambda f: print("M10 input failed:",f.exception(),flush=True)
                                       if f.exception() else None)
                try:
                    launch(a.exe,a.data,timed if a.expire else a.slot,profile,game,stop,timeout=a.timeout,env_extra=env,
                           route=wine_route(a))
                finally:
                    done.set()
                    task.result()
        elif a.mode=="repeat":
            fixtures=REPO/"game/tests/routes/vk_story_fixtures"
            env["PAL4_PC_LIVE_WAYPOINTS"]="1"
            route=["--route",fixtures/"opening_inputs.txt",
                   "--route-waypoints",fixtures/"m01_cave_memory_near_waypoints.txt",
                   "--test-route-camera-relative","--audio-backend","null",
                   "--test-position-scene","M01/1","--test-position",440.653,-65,-780.273,
                   "--test-seconds",a.timeout,"--test-loaded-story",10600,"--test-stop-story",10700,
                   "--test-combat-inputs","--test-combat-normal","--test-combat-input-interval",3,
                   "--test-combat-seed",1,"--test-story-speed-10x","--test-combat-speed-10x"]
            launch(a.exe,a.data,a.slot,profile,game,stop,timeout=a.timeout,env_extra=env,route=route)
        elif a.mode=="loss":
            # The stock combat input driver treats every non-victory as a
            # failed route. Let the fast enemy take its own first turn and
            # assert the actual loss and original VM continuation below.
            fixtures=REPO/"game/tests/routes/vk_story_fixtures"
            route=["--route",fixtures/"opening_inputs.txt",
                   "--route-waypoints",fixtures/"m01_cave_memory_near_waypoints.txt",
                   "--test-route-camera-relative","--audio-backend","null",
                   "--test-position-scene","M01/1","--test-position",440.653,-65,-780.273,
                   "--test-seconds",a.timeout,"--test-loaded-story",10600,
                   "--test-stop-story",10700,"--test-story-speed-10x"]
            launch(a.exe,a.data,a.slot,profile,game,stop,timeout=a.timeout,env_extra=env,route=route)
        else:
            launch(a.exe,a.data,a.slot,profile,game,stop,timeout=a.timeout,env_extra=env)
    check(src==sha(a.slot) and sha(game/"private/save/0.dat")==
          (hashlib.sha256(private).hexdigest() if a.expire else src),"Input save changed")
    log=(game/"logs/runtime.log").read_text("utf8",errors="replace")
    if a.unplug:
        check(restoring and not wine and stop in log and "story node enter=" not in log and
              "content room enter=" not in log and "fatal=" not in log,"residual node after unmount")
        print("PASS no extension dispatch with inactive layer; original scene continued")
        return
    cursor=-1
    if a.expire:
        cursor=log.index("game call 203 story 61002 i:6 s:66756e6332303034")
        for marker in ("portrait countdown expired world=M10 entry=void func2004()",
                       "game call 92 story 61002 i:2585 i:1","state exchange PALIV_SCENE -> PALIV_COMBAT",
                       "state exchange PALIV_COMBAT -> PALIV_SCENE"):
            cursor=log.index(marker,cursor+1)
        check(log.count("game call 99 story 61002 i:3253")==1 and
              "game call 99 story 61002 i:3253 i:95 b:0" in log and "entry=void func7002()" not in log,
              "expected only the original expiry cleanup, not a manual hand-in")
    elif wine:
        for marker in ("EVF push world=M10 entry=void func7002()","game call 233 story 61002",
                       "game call 190 story 61002 i:3253",f"game call 99 story 61002 i:3253 i:{95 if a.partial else 99} b:1"):
            cursor=log.index(marker,cursor+1)
        check(log.count("game call 99 story 61002 i:3253")==1,"unexpected wine debit count")
        if a.partial:
            check("story node enter=" not in log and "story=61002" in log[log.index(stop):],"premature story handoff")
            print("PASS partial hand-in: 95 debited once, 61002, no extension dispatch")
            return
    if a.checkpoint:
        check(log.find(stop,cursor+1)>=0,"checkpoint publication was not observed")
        output=anchor/"save/21.dat"
        base,record=read_anchor(output)
        check(base==a.slot.read_bytes(),"checkpoint polluted cold base")
        if a.mode=="post":
            check(record["label"]=="cleared" and 0<log.index("story node result=win")<
                  log.index("content room leave=")<log.index(stop),"wrong post-battle boundary")
        check(record["story"]==(61002 if wine else 10600),"wrong trigger progress")
        print("PASS anchor",output,"base unchanged",src,record)
        return
    if a.mode=="post" and restoring:
        check(0<log.index("story restore=cleared")<log.index("story checkpoint=retired")<
              log.index("story node exit=story/nodes/trial mode=resume")<log.index(stop),"resume boundary")
        check(log.count("story node enter=")==1 and "story node battle=" not in log and
              "content room enter=" not in log,"post-battle replay")
        print("PASS post-battle resume once, no battle replay")
        return
    if a.mode=="missing":
        pos=-1
        for marker in ("content room enter=","story node operation failed:","content room leave=",
                       "story node exit=story/nodes/trial mode=original",stop):
            pos=log.index(marker,pos+1)
        check("story node battle=" not in log and "fatal=" not in log,"dirty fallback")
        print("PASS refused unavailable template and resumed original")
        return
    if a.mode=="loss":
        pos=-1
        for marker in ("content room enter=","content encounter mounted","story node battle=",
                       "content encounter released","story node result=loss","restored=[]",
                       "content room leave=","story node exit=story/nodes/trial mode=original",stop):
            pos=log.index(marker,pos+1)
        check(log.count("story node battle=")==1 and "fatal=" not in log,"dirty loss")
        print("PASS encounter loss restored party and returned to original")
        return
    for marker in (
        "story node enter=story/nodes/trial","story restore=threshold" if restoring else "story checkpoint=threshold","op=\"room\"",
        "story node battle=2586 party=[1001]","story node result=win","op=\"leave\"",
        "story checkpoint=retired","story node exit=story/nodes/trial mode=resume"
    )+(("story node enter=story/nodes/after","story node exit=story/nodes/after mode=resume")
       if a.mode=="chain" else ())+ (stop,):
        where=log.find(marker,cursor+1)
        check(where>=0,"Missing or out of order: "+marker)
        cursor=where
    battles=2 if a.mode=="repeat" else 1
    check(log.count("story node battle=")==battles and log.count("story node result=win")==battles
          and log.count("story node enter=story/nodes/trial")==1,
          "Unexpected reentry")
    for marker in ("story node rejected","story node operation failed","fatal=","NewGame stopped:"):
        check(marker not in log,marker)
    count=log.count('op="dialogue"')
    expected=(53 if restoring else 61) if a.mode in ("wine","full") else (2 if restoring else 3)
    check(count==expected,"Unexpected dialogue count: "+str(count))
    check(log.count("content encounter mounted id=2586")==battles and log.count("content encounter released owner=")==battles
          and log.count("content room presented actors=")==1 and log.count("content room leave=")==1,
          "missing real scene or battle evidence")
    if wine:
        check("game call 75 story 61003" in log[log.index("story node exit=story/nodes/trial"):cursor],
              "Missing original player unlock")
    starts=sum("audio mixer sound started" in line and "member=dtrial_" in line for line in log.splitlines())
    if wine:
        check(starts==count,"missing signed voice starts: "+str(starts))
        if not restoring:
            check(log.count("member=dtrial_wine_003.mp3")==int(a.expire) and
                  log.count("member=dtrial_wine_002.mp3")==int(not a.expire),"wrong wine result branch")
    result=dict(mode=a.mode,source=src,checkpoint=True,won=True,battles=battles,continued=True,dialogue=count,
                profile=sha(profile/"profile.lock"),mixerVoiceStarts=starts,speakerVerified=False,expired=a.expire)
    if wine and not a.expire:
        frames=(game/"logs/combat-inputs.jsonl").read_text("utf8").splitlines()
        snapshots=[json.loads(line) for line in frames
                   if '"scene_before_combat"' in line or '"scene_after_combat"' in line]
        check([r["event"] for r in snapshots]==["scene_before_combat","scene_after_combat"],
              "expected one scene battle round trip")
        before,after=snapshots
        check(before["players"]==after["players"] and before["money"]==after["money"],
              "temporary fight changed the base party")
        result.update(party=[p["role"] for p in after["players"]],money=after["money"])
        if "view/observer" in json.loads((profile/"profile.lock").read_bytes())["resources"]:
            begin=log.index("story node enter=")
            end=log.index("story node exit=",begin)
            check("view/observer bind" not in log[begin:end],"observer stole the node camera")
            pos=-1
            # Early interaction can preempt the very first exploration tick;
            # there is then no observer lease to release on entry.
            if not a.early or "view/observer bind" in log[:begin]:
                pos=log.index("view/observer bind")
                pos=log.index("view/observer release",pos+1)
            for marker in ("story node enter=","story node exit=","view/observer bind",stop):
                pos=log.index(marker,pos+1)
            result["viewRestored"]=True
    if a.expire:
        result.update(timerSeconds=6,assistedCombat=True,callback="func2004")
    (a.output/"evidence.json").write_text(json.dumps(result,indent=2),encoding="utf8")
    print(result)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("packages","exe","data","slot","output"):
        p.add_argument("--"+name,type=lambda x:Path(x).resolve(),required=True)
    p.add_argument("--mode",choices=["short","chain","wine","full","missing","post","loss","repeat"],default="short")
    p.add_argument("--unplug",type=lambda x:Path(x).resolve(),help="read the same layered M01 checkpoint with only the base active")
    p.add_argument("--profile",type=lambda x:Path(x).resolve(),help="explicitly use a signed combined profile")
    p.add_argument("--checkpoint",action="store_true",help="stop after publishing a private 21.dat anchor")
    p.add_argument("--resume",action="store_true",help="load a captured 21.dat and verify only the remaining lines")
    p.add_argument("--early",action="store_true",help="interact without waiting for the first idle tick")
    p.add_argument("--partial",action="store_true",help="negative control with the original partial hand-in (95 jars)")
    p.add_argument("--expire",action="store_true",help="use a six-second private countdown copy of the 95-jar slot")
    p.add_argument("--at",type=float,nargs=3,default=[-85,-3,-70],help="wine test-only initial x y z")
    p.add_argument("--audio",default="null",help="wine route backend")
    p.add_argument("--timeout",type=int,default=600)
    p.add_argument("--read",action="store_true",help="Verify existing private folder only")
    verify(p.parse_args())
