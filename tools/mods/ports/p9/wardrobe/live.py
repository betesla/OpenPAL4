"""Authorize a disabled asset pack, draw a private wardrobe and revoke it without restarting."""
from pathlib import Path
import argparse
import json
import sys
import shutil
import time

mods=Path(__file__).resolve().parents[3]
sys.path[:0]=[str(mods/"manager"),str(mods/"dev")]
from manager import Manager
from wardrobe import inspect,authorize,revoke
from player import Player
from visual import observe


def run(a):
    a.out.mkdir(parents=True, exist_ok=False)
    manager=Manager(a.out/"manager",a.host)
    item=json.loads((a.fixture/"receipt.json").read_bytes())
    package=item["id"]
    manager.trust_package("local.fixture",package,item["signer"])
    manager.install_batch([dict(id=package,author="local.fixture",path=item["archive"],sha256=item["digest"])])
    assert inspect(manager,package)["resources"]==[item["resource"]]
    root=a.out/"runtime"
    for f in ("trust.json","profile.json","profile.lock","library"):
        dst=root/f
        root.mkdir(exist_ok=True)
        if f=="library":
            shutil.copytree(a.profile/f,dst)
        else:
            shutil.copyfile(a.profile/f,dst)
    assert package not in json.loads((root/"profile.json").read_bytes())["enabled"]
    candidate=dict(root=str(root),digest=json.loads((a.profile/"apply.json").read_bytes())["lockSha256"])
    game=Player(a.out,a.exe,a.data,a.slot,inspection=True)
    evidence={}
    def shot(label):
        value=observe(game,a.out,False,{})
        evidence[label]={k:value[k] for k in ("image","frame","scene")}
    def wait(marker):
        for _ in range(35):
            game.send("resume",frames=3)
            trace=(game.root/"logs/runtime.log").read_text(encoding="utf8",errors="replace")
            if marker in trace:return
            if "wardrobe fallback" in trace:break
            time.sleep(.08)
        raise RuntimeError((marker,[s for s in trace.splitlines() if "wardrobe" in s][-5:]))
    try:
        game.start(candidate)
        observe(game,a.out,True,dict(when=dict(state=1,hud=True,waiting=False,camera=True),timeoutMs=90000))
        shot("before")
        active=authorize(manager,root,package,item["resource"].split("/")[2],"body",[item["resource"]])
        wait("wardrobe submitted revision="+active["revision"])
        shot("preview")
        hits=(game.root/"hits.jsonl").read_text("utf8")
        assert "wardrobe.asset" in hits and item["resource"] in hits
        revoke(root)
        wait("wardrobe restored revision="+active["revision"])
        shot("restored")
        assert game.epoch==1 and game.alive
        (a.out/"receipt.json").write_text(json.dumps(evidence,ensure_ascii=False,indent=2),encoding="utf8")
        print("PASS live grant, signed read, draw, revoke and restore",game.process.pid)
    finally:
        game.close()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("host","fixture","profile","exe","data","slot","out"):
        p.add_argument("--"+k,type=Path,required=True)
    run(p.parse_args())
