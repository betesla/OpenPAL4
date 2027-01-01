"""Author four independent packages and reproducible profiles for presentation tracks."""
from package import run, write, MODS
from pathlib import Path
import argparse
import json
import shutil
import sys


def kite():
    # Double-sided folded wing and deck. Rider origins are on the local Y=0 plane.
    faces=[]
    def triangle(a,b,c,color):
        faces.extend([[a,b,c,color],[c,b,a,color]])
    for side in (-1,1):
        left=[side*10,0,-72]
        right=[side*10,0,72]
        tip=[side*80,13,-50]
        high=[side*29,7,25]
        tail=[side*35,-6,-93]
        triangle(left,right,high,[.94,.68,.21])
        triangle(left,high,tip,[.09,.72,.65])
        triangle(left,tip,tail,[.12,.32,.41])
        triangle(left,[0,0,-72],[0,0,72],[.63,.18,.18])
        triangle(left,[0,0,72],right,[.85,.43,.15])
    return faces


def descriptions():
    return {
        "shoulder":("camera/layer/shoulder",dict(schema=1,order=10,joint=1001,seconds=6,
                    collision=True,keys=[[0,[30,9,-97]],[1,[30,9,-97]]])),
        "shake":("camera/layer/shake",dict(schema=1,order=20,joint=-1,seconds=.62,
                    collision=True,keys=[[0,[0,0,0]],[.2,[-2,1,0]],[.4,[2,-2,0]],[.7,[-1,0,0]],[1,[0,0,0]]])),
        "dye":("outfit/layer/garnet",dict(schema=1,order=20,joint=1001,weight=.26,
                    hook="",atomic=-1,material=-1,seconds=3,
                    keys=[[0,[1,.19,.28]],[.5,[.27,.53,1]],[1,[1,.19,.28]]])),
        "kite":("travel/presentation",dict(schema=1,speed=.9,mesh=kite(),
                    keys=[[0,[0,0,0]],[.28,[295,153,0]],[.75,[-280,104,0]],[1,[0,0,0]]]))
    }


def authored(original,assembly):
    docs={name:{key:doc} for name,(key,doc) in descriptions().items()}
    if assembly:
        sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
        from outfit.assembly import tracks
        doc=json.loads((original/"projects/beifeng7p.swordflight/content/route.json").read_bytes())
        docs.update(tracks(doc["rigs"]))
        docs["kite"]["travel/presentation"].update(schema=2,tangent=True,
            attitude=[[4,0,0],[9,12,29],[-7,-12,-31],[0,0,0]],
            framing=[[270,120,0],[366,82,47],[315,179,-36],[180,134,0]])
    return docs


def make(o):
    root=o.out.resolve()
    lib=root/"library"
    lib.mkdir(parents=True,exist_ok=False)
    trust=json.loads((o.original/"trust.json").read_bytes())
    for name in ("pal4.base","beifeng7p.swordflight"):
        shutil.copyfile(o.original/"library"/(name+".p4mod"),lib/(name+".p4mod"))
    trust={k:v for k,v in trust.items() if (lib/(k+".p4mod")).is_file()}
    for name,docs in authored(o.original,o.assembly).items():
        package="tracks."+name
        project=root/"projects"/package
        (project/"content").mkdir(parents=True)
        manifest=dict(format=1,id=package,role="extension",version="1.0.0",
                      hostApi="^1.0.0",resources={})
        for index,(key,doc) in enumerate(docs.items()):
            path="content/track.json" if not index else f"content/track{index}.json"
            write(project/path,doc)
            manifest["resources"][key]=path
        if name in ("gesture","cuff","streamer"):
            cap="vk.pose.layer@1" if name=="gesture" else "vk.outfit.slot@1"
            manifest["requires"]=dict(capabilities=[cap])
        if name=="kite" and o.assembly:manifest["version"]="1.1.0"
        write(project/"mod.json",manifest)
        trust[package]=run(sys.executable,"-B",MODS/"build.py",project,lib/(package+".p4mod"),
                           "--host",o.host,"--key",o.key)["publicKey"]
    write(root/"trust.json",trust)
    write(root/"profile.json",dict(base="pal4.base",enabled=list(trust)[1:]))
    profiles={"shoulder":["tracks.shoulder"],"original":[],
                         "walk":["tracks.shoulder","tracks.shake","tracks.dye"],
              "plain":["beifeng7p.swordflight"],"invalid":["tracks.kite"]}
    if o.assembly:
        profiles["cuff"]=["tracks.cuff"]
        profiles["both"]=["tracks.cuff","tracks.streamer","tracks.gesture"]
        profiles["walk"]+=profiles["both"]
        # Only the isolated presentation may retire mid-flight. Keep the
        # independently mounted rig/pose providers until the landing safe point.
        profiles["flight-only"]=profiles["plain"].copy()
        profiles["plain"]+=profiles["both"]
    for name,enabled in profiles.items():
        folder=root/name
        folder.mkdir()
        shutil.copytree(lib,folder/"library")
        write(folder/"trust.json",trust)
        write(folder/"profile.json",dict(base="pal4.base",enabled=enabled))


def verify(o):
    names=[".","shoulder","original","walk","plain","invalid"]
    if (o.out/"cuff").is_dir():names+=["cuff","both"]
    if (o.out/"flight-only").is_dir():names.append("flight-only")
    for name in names:
        root=o.out/name
        lock=root/"profile.lock"
        def command(op):
            return run(o.host,op,root/"library",root/"trust.json",root/"profile.json",lock)
        if name=="invalid":
            try:command("apply")
            except SystemExit as error:
                if not any(key in str(error) for key in ("view/modal","travel/presentation")):raise
                print("missing route rejected",error)
                continue
            raise RuntimeError("Accepted custom carrier without underlying route")
        state=command("apply")
        write(root/"apply.json",state)
        replay=command("replay")
        if state["lockSha256"]!=replay["lockSha256"]:raise RuntimeError("lock changed")
        print(name,state["lockSha256"])


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ("original","key","out","host"):p.add_argument("--"+arg,type=Path,required=arg in ("host","out"))
    p.add_argument("--verify",action="store_true")
    p.add_argument("--assembly",action="store_true")
    args=p.parse_args()
    if args.verify:verify(args)
    else:make(args)
