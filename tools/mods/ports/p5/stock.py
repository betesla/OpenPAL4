"""Compare a fixed player frame with a previous unmodified base capture, not a re-recorded golden."""
from pathlib import Path
import argparse
import json
import sys
from PIL import Image, ImageChops

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"dev"))
from player import Player, atomic, require
from evidence import snapshot


def compare(a):
    a.out.mkdir(parents=True)
    slot=a.reference/"checkpoint/0.dat"
    old=json.loads((a.reference/"player-001/preview.json").read_bytes())
    locked=json.loads((a.base/"apply.json").read_bytes())
    require(locked["lockSha256"]==old["lock"],"baseline","Stock package changed")
    player=Player(a.out,a.exe,a.data,slot)
    try:
        start=player.start(dict(root=str(a.base),digest=old["lock"]))
        require(start["lockSha256"]==old["lock"],"lock","Unexpected runtime profile")
        frame=player.send("resume",frames=45-start["frame"])
        photo=snapshot(player,frame,a.out/"frame45.png")
        player.verify_inputs()
        with Image.open(a.reference/"view.png") as before,Image.open(photo["path"]) as now:
            require(before.size==now.size,"size","Different capture dimensions")
            diff=ImageChops.difference(before.convert("RGB"),now.convert("RGB"))
            r,g,b=diff.split()
            pixels=sum(ImageChops.lighter(ImageChops.lighter(r,g),b).histogram()[1:])
        scene=frame["scene"]
        result=dict(reference=str(a.reference),pixels=pixels,frame=frame["frame"],
                    image=photo,scene=scene,lock=old["lock"],display=player.check_display())
        atomic(a.out/"proof.json",result)
        print("base",scene["world"],scene["story"],"frame",frame["frame"],"changed pixels",pixels)
        require(not pixels and frame["frame"]==45,"stock.frame","Base render changed")
    finally:
        player.close()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("exe","data","out","base","reference"):
        p.add_argument("--"+key,type=lambda x:Path(x).resolve(),required=True)
    compare(p.parse_args())
