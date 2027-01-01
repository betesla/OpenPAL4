"""Test a same-signer local upgrade after a real stock HUD overlap. No engine or native UI changes."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE=Path(__file__).resolve().parent
TOOLS=HERE.parents[1]
sys.path[:0]=[str(TOOLS/"manager"),str(TOOLS/"dev"),str(TOOLS)]
from manager import Manager, read
from player import Player, require, atomic
from evidence import snapshot

VOICE="classic.voice"


def run(a):
    out=a.out
    out.mkdir(parents=True,exist_ok=False)
    manager=Manager(out/"manager",a.host)
    profile=read(a.classic/"profile.json",{})
    items=[]
    for name,key in read(a.classic/"trust.json",{}).items():
        manager.trust_package(name,name,key)
        items.append(dict(id=name,author=name,path=a.classic/"library"/(name+".p4mod")))
    manager.install_batch(items,approved_authors=[i["id"] for i in items])
    old=manager.preview(profile)
    previous=manager.activate(old)
    project=out/"voice-101"
    shutil.copytree(HERE/"dialogue",project)
    manifest=read(project/"mod.json",{})
    manifest["version"]="1.0.1"
    atomic(project/"mod.json",manifest)
    panel=project/"content/panel.json"
    layout=read(panel,{})
    for i,button in enumerate(layout["controls"]):
        button.update(x=16+102*i,y=68)
    atomic(panel,layout)
    archive=out/(VOICE+".p4mod")
    subprocess.run([sys.executable,"-B",TOOLS/"build.py",project,archive,
                    "--host",a.host,"--key",a.key],check=True,stdout=subprocess.DEVNULL)
    manager.install_batch([dict(id=VOICE,author=VOICE,path=archive)])
    require(manager.status()["planned"]==previous["planned"],"upgrade","unexpected auto-activation")
    new=manager.preview(profile)
    active=manager.activate(new)
    require(manager.rollback()["planned"]==previous["planned"],"rollback","wrong old generation")
    require(manager.rollback()["planned"]==active["planned"],"restore","wrong new generation")
    proof={}
    for version,candidate in (("1.0.0",old),("1.0.1",new)):
        current=candidate["plan"]
        require(current["lock"]["packages"][VOICE]["version"]==version,"version",version)
        folder=out/version
        folder.mkdir()
        player=Player(folder,a.exe,a.data,a.slot)
        try:
            state=player.start(dict(root=candidate["root"],digest=current["lockSha256"]))
            state=player.send("resume",frames=45-state["frame"])
            proof[version]=dict(view=snapshot(player,state,folder/"view.png"),lock=current["lockSha256"],
                                display=player.check_display(),frame=state["frame"])
            player.verify_inputs()
        finally:
            player.close()
    require(proof["1.0.0"]["frame"]==proof["1.0.1"]["frame"],"time","different frames")
    require(proof["1.0.0"]["view"]["sha256"]!=proof["1.0.1"]["view"]["sha256"],
            "layout","UI did not appear or the change was invisible")
    atomic(out/"layout.json",dict(proof=proof,rollback=True))
    print("PASS same publisher update, restore, two VK frames. Verify visibility visually.")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("exe","data","slot","host","classic","key","out"):
        p.add_argument("--"+k,type=Path,required=True)
    run(p.parse_args())
