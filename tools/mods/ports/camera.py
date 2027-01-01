"""Reproduce the first-person port with identical input, then toggle in a running VK instance."""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"dev"))
from player import Player, atomic, require, ProjectError
from evidence import snapshot, verify_image
from PIL import ImageChops


def measure(args):
    args.output.mkdir(parents=True,exist_ok=False)
    cases=json.loads((args.mix/"report.json").read_bytes())["cases"]
    runs={}
    for name in ("base",args.view,"all"):
        folder=args.output/name
        folder.mkdir()
        player=Player(folder,args.exe,args.data,args.slot)
        try:
            first=player.start(cases[name])
            require(first["lockSha256"]==cases[name]["digest"],"unexpected.lock",name)
            view=player.send("resume",frames=45-first["frame"])
            photo=snapshot(player,view,folder/"view.png")
            state=player.send("status")
            row=dict(view=photo,pid=player.process.pid,scene=view["scene"],frame=view["frame"],
                     lock=state["lockSha256"],display=player.check_display(),
                     hits=state.get("engineHits",{}),failures=state.get("engineFailures",{}))
            if name==args.view:
                row["steps"]=[]
                for tag in ("base",args.view):
                    before=player.send("status")
                    try:
                        applied=player.send("apply",root=cases[tag]["root"],expectedGeneration=before["generation"])
                    except ProjectError as error:
                        row["steps"].append({"rejected":error.diagnostic})
                        break
                    require(applied["lockSha256"]==cases[tag]["digest"],"apply.lock",tag)
                    frame=player.send("resume",frames=6)
                    after=player.send("status")
                    row["steps"].append(dict(profile=tag,generation=after["generation"],
                        hits=after.get("engineHits",{}),failures=after.get("engineFailures",{}),
                        image=snapshot(player,frame,folder/("switch-"+tag+".png"))))
            player.verify_inputs()
            runs[name]=row
            if name!="base":
                diff=ImageChops.difference(verify_image(runs["base"]["view"]),verify_image(photo))
                r,g,b=diff.split()
                row["pixels"]=sum(ImageChops.lighter(ImageChops.lighter(r,g),b).histogram()[1:])
            print(name,row.get("pixels"),len(row["hits"]),len(row["failures"]),flush=True)
            atomic(args.output/"camera.json",runs)
        finally:
            player.close()
    primary=runs[args.view]
    require(primary["pixels"]>0 and all(not entry["failures"] for entry in runs.values()),
            "view.effect","No visible difference or a hook error")
    require([row.get("generation") for row in primary["steps"]]==[2,3]
            and not any(row.get("failures") for row in primary["steps"])
            and not primary["steps"][0]["hits"]
            and any("32cb711bf681e01a.frame" in k for k in primary["steps"][1]["hits"]),
            "view.hot","A disabled hook ran, or enabling did not restore the pose hook")
    for tag in (args.view,"all"):
        require(any("32cb711bf681e01a.frame" in k and v["count"]>0 for k,v in runs[tag]["hits"].items()),
                "view.hook","Camera pose frame was never hit")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for k in ("mix","exe","data","slot","output"):
        parser.add_argument("--"+k,type=Path,required=True)
    parser.add_argument("--view",default="set0")
    measure(parser.parse_args())
