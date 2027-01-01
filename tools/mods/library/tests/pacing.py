"""PC hidden player: compare a real dialogue with two clock domains and an actual Esc hold."""
import argparse
import ctypes as c
from ctypes import wintypes as w
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

TOOLS=Path(__file__).resolve().parents[2]
REPO=TOOLS.parents[1]
sys.path.insert(0,str(TOOLS/"combat"))
from live import displays

PAGE=re.compile(r"presentation page id=(\d+) page=(\d+) length=(\d+) finished=(\d) text=(\d+) voice=(\d+) ms=(\d+)")


def require(value,error):
    if not value:raise ValueError(error)


def post(game,vk,scan,down):
    # Only the single hidden SDL window belonging to our own child. Do not
    # send machine-wide input; never activate a window or touch another player.
    user=c.WinDLL("user32",use_last_error=True)
    callback=c.WINFUNCTYPE(w.BOOL,w.HWND,w.LPARAM)
    user.EnumWindows.argtypes=[callback,w.LPARAM]
    user.GetWindowThreadProcessId.argtypes=[w.HWND,c.POINTER(w.DWORD)]
    user.IsWindowVisible.argtypes=[w.HWND]
    user.GetClassNameW.argtypes=[w.HWND,w.LPWSTR,c.c_int]
    user.PostMessageW.argtypes=[w.HWND,w.UINT,w.WPARAM,w.LPARAM]
    windows=[]
    @callback
    def visit(hwnd,_):
        pid=w.DWORD()
        user.GetWindowThreadProcessId(hwnd,c.byref(pid))
        if pid.value==game.pid and not user.IsWindowVisible(hwnd):
            name=c.create_unicode_buffer(128)
            user.GetClassNameW(hwnd,name,len(name))
            if name.value.startswith("SDL_app"):windows.append(hwnd)
        return True
    user.EnumWindows(visit,0)
    require(game.poll() is None and len(windows)==1,"no unique hidden SDL target")
    require(user.PostMessageW(windows[0],0x100 if down else 0x101,vk,
                (0 if down else 0xc0000000)|(scan<<16)|1),"window rejected key")


def observe(a,mode):
    root=a.out/mode
    logs=root/"logs"
    logs.mkdir(parents=True)
    private=root/"private"
    private.mkdir()
    profile=getattr(a,mode)
    lock=(profile/"profile.lock").read_bytes()
    receipt=dict(profile=str(profile),lock=hashlib.sha256(lock).hexdigest())
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_","VK_","SDL_"))}
    env.update(PAL4_TEST_DISPLAY="1",PAL4_TRACE_PRESENTATION="1",PAL4_MOD_ROOT=str(profile),
               PAL4_MOD_LOG=str(root/"mods.jsonl"),__COMPAT_LAYER="HIGHDPIAWARE")
    cmd=[a.exe,"--hidden","--start-new-game","--skip-movies","--test-game-seed",1,
         "--test-seconds",a.timeout,"--audio-backend","null","--width",800,"--height",600,
         "--data",a.data,"--logs",logs,"--save-root",private]
    receipt["command"]=list(map(str,cmd))
    receipt["monitors"]=displays()
    with (root/"stdout.log").open("wb") as stdout,(root/"stderr.log").open("wb") as stderr:
        game=subprocess.Popen(receipt["command"],cwd=REPO,stdout=stdout,stderr=stderr,env=env)
        runtime=logs/"runtime.log"
        begin=last=time.monotonic()
        first=complete=None
        stage="wait"
        try:
            while time.monotonic()-begin<a.timeout:
                time.sleep(.03)
                if game.poll() is not None:raise RuntimeError(f"{mode}: player exited {game.returncode} at {stage}")
                if not runtime.exists():continue
                text=runtime.read_text("utf8",errors="replace")
                now=time.monotonic()
                matches=[tuple(map(int,m)) for m in PAGE.findall(text)]
                if not matches:
                    # New Game may be waiting for a tutorial confirmation.
                    if now-last>.8 and "test_display " in text and now-begin>1:
                        post(game,0x0d,0x1c,True)
                        post(game,0x0d,0x1c,False)
                        last=now
                    continue
                if first is None:
                    first=matches[0]
                    require(first[4]==(100 if mode=="off" else 400),f"{mode}: wrong text clock {first}")
                    receipt["first"]=first
                if not complete:
                    complete=next((m for m in matches if m[:2]==first[:2] and m[3]),None)
                    if not complete:continue
                    receipt["pageMs"]=complete[6]-first[6]
                    stage="stable"
                    last=now
                if stage=="stable":
                    require(all(m[:2]==first[:2] for m in matches),"dialogue clock implicitly confirmed a page")
                    if now-last<.45:continue
                    if mode!="both":break
                    post(game,0x1b,0x01,True)
                    stage="hold"
                    last=now
                elif stage=="hold":
                    if "presentation story planned=4" not in text or len({m[:2] for m in matches})<2:
                        require(now-last<12,"hold failed to advance a real dialogue: "+str(root))
                        continue
                    post(game,0x1b,0x01,False)
                    stage="release"
                    last=now
                elif stage=="release" and now-last>.6:
                    require(text.count("presentation story hold=1 steps=4")==1 and
                            text.count("presentation story hold=0 steps=1")==1 and
                            "presentation story planned=1" in text,"gesture did not return to ordinary speed")
                    receipt["pages"]=matches
                    break
            else:raise TimeoutError(f"{mode}: {stage}, {runtime}")
            display=next((s for s in text.splitlines() if s.startswith("test_display ")),"")
            require("desktop=3840x2160" in display and "saved_display_restore=skipped" in display,
                    "wrong private display policy")
            require("fatal=" not in text and not "NewGame stopped:" in text,"player failed")
            receipt.update(display=display,mode=mode,status="observed")
            print(mode,first,"ms",receipt["pageMs"],flush=True)
            return receipt
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(20)
            receipt.update(elapsed=time.monotonic()-begin,pid=game.pid,exit=game.returncode,phase=stage)
            (root/"receipt.json").write_text(json.dumps(receipt,indent=2),encoding="utf8")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("exe","data","off","dialogue","both","out"):
        p.add_argument("--"+name,required=True,type=lambda s:Path(s).resolve())
    p.add_argument("--timeout",type=int,default=120)
    a=p.parse_args()
    require(not a.out.exists() and not a.out.is_relative_to(REPO),"fresh directory outside the worktree required")
    rows=[observe(a,k) for k in ("off","dialogue","both")]
    require(len({tuple(r["first"][:3]) for r in rows})==1,"different opening pages")
    require(rows[0]["pageMs"]>0 and rows[1]["pageMs"]<rows[0]["pageMs"],"real page did not accelerate")
    (a.out/"result.json").write_text(json.dumps(rows,indent=2),encoding="utf8")
    print("PASS same opening, local typewriter acceleration, Esc hold and restore")
