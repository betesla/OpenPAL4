"""Rebuild the two mobile ports from the owner's original publication, not game files."""
import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import zipfile
import zlib
from pathlib import Path

MODS=Path(__file__).resolve().parents[3]
HASH="b7c9b239c1e2827795fe5d822df82209e180ae2918bb99d1c590d1d82bf1c032"


def write(path,data):
    path.write_text(json.dumps(data,ensure_ascii=False,indent=2)+"\n",encoding="utf8")


def tables(text,key):
    # Only literal numeric aggregate data from the shipping source. Never execute it.
    fragment=text.split(key+"[] = {",1)[1].split("};",1)[0]
    fragment=re.sub(r"//[^\n]*","",fragment).replace("f","").replace("{","[").replace("}","]")
    fragment=re.sub(r"(?<![0-9])\.(?=\d)","0.",fragment)
    return json.loads("["+fragment.rstrip().rstrip(",")+"]")


def flight(project,source):
    with zipfile.ZipFile(next(source.glob("*.p4mod.zip"))) as archive:
        grid=archive.read("bin/china.dem")
        if hashlib.sha256(grid).hexdigest()!=HASH:raise ValueError("Expected 1.1.0's original DEM")
        for name in ("NOTICES.txt","LICENSE","SIERRA-WATER-LICENSE.txt"):
            (project/name).write_bytes(archive.read("bin/"+name))
    with zipfile.ZipFile(next(source.glob("*-source.zip"))) as archive:
        def header(filename):
            return archive.read("src/tools/portable/seamless_flight/"+filename+".h").decode("utf8")
        rigs=tables(header("rider_pose"),"rigs")
        styles=tables(header("rider_pose"),"styles")
        weapons=re.findall(r'\{"([A-Z0-9]+)","([A-Z0-9]+)"\}',header("flight_mod/gear"))
    if (len(rigs),len(styles),len(weapons))!=(7,4,25):raise ValueError("Unexpected rig or blade catalog")
    surface=zlib.decompress(grid[237:])
    if len(surface)!=2049*1537*2:raise ValueError("Unexpected raster size")
    (project/"route.bin").write_bytes(surface)
    anchors={}
    for i in range(21):
        key,x,z=struct.unpack_from("<3sff",grid,6+11*i)
        anchors[key.decode("ascii")]=[(x+1344)/6,(z+1536)/6]
    spec=dict(schema=2,grid="journey/terrain.i16",size=[2049,1537],markers=anchors,
              scale=[48,.5],clip="C01",seats=[0,0,0],blades=2,rate=100,wind=65,
              offsets=[[[0,0,0]],[[-.98,0,.35],[.98,.18,-.35]],[[0,0,.70],[-1.83,.19,-.50],[1.83,.10,-.36]],
                       [[-.82,0,.76],[.82,.10,.58],[-2.41,.32,-.60],[2.41,.22,-.44]]],
              rigs={str(101+i):r for i,r in enumerate(rigs)},styles=styles,
              equipment={str(3501+i):v for i,v in enumerate(weapons)},fallback=["WT15","WT15"])
    write(project/"route.json",spec)
    return {"view/modal":"content/route.json","vfs/journey/terrain.i16":"content/route.bin",
            **{"notice/journey/"+name.lower():"content/"+name for name in ("NOTICES.txt","LICENSE","SIERRA-WATER-LICENSE.txt")}}, {
                "rate":(100,75,200),"blades":(2,0,4),"wind":(65,0,100),**{f"seat{i}":(0,0,4) for i in range(1,4)}}


def observer(project,source):
    original=(source/"src/view.h").read_text("utf8")
    if "8.7f" not in original or "4.6f" not in original:raise ValueError("Expected 0.4.9 eye model")
    write(project/"eye.json",dict(schema=2,frame=-1,offset=[0,4.6,8.7],capture=True,fov=90,maskWeight=.26,
                                  hideHooks=["FACE","HEAD","HAIR"],hideAtomics=[],stable=1.7,
                                  collars=[1,2],sensitivity=9,pitch=0,direct=True))
    return {"view/observer":"content/eye.json"},{"sensitivity":(9,1,60),"fov":(90,55,120),"pitch":(0,-89,86)}


def run(*cmd):
    p=subprocess.run(cmd,capture_output=True,timeout=150)
    if p.returncode:raise SystemExit((p.stderr or p.stdout).decode("utf8","replace")[:1600])
    return json.loads(p.stdout)["data"]


def direct(project,manifest,inset):
    camera="view/observer" in manifest["resources"]
    api="camera.provider" if camera else "travel.sample"
    path=project/manifest["resources"]["view/observer" if camera else "view/modal"]
    doc=json.loads(path.read_bytes())
    keys={"cycle":"PageDown","inset":"V"} if camera else {"fast":"F","map":"Backspace","skip":"Escape"}
    doc.update(schema=3,director="director",bindings=[dict(id=id,key=key) for id,key in keys.items()])
    write(path,doc)
    src=Path(__file__).with_name("camera.ts" if camera else "travel.ts")
    constants=("const eye:any="+json.dumps(doc)+";\nconst defaultInset:boolean="+json.dumps(inset)
               if camera else "const styles:any[]="+json.dumps(doc["styles"]))
    (project/"src").mkdir()
    (project/"src/main.ts").write_text(constants+";\n"+src.read_text("utf8"),"utf8")
    caps=["vk.actor.resolve@1","vk.input.action@1"]
    caps+=["vk.camera.provider@1","vk.pose.sample@1","vk.visibility.lease@1"] if camera else ["vk.travel.sample@1","vk.travel.handoff@1"]
    manifest.update(version="0.5.0" if camera else "1.2.0",entry="src/main.ts",requires=dict(capabilities=caps),
                    provides={api:dict(version="1.0.0",multi=True,
                        structured=dict(director=dict(input="json",output="json")))})
    if camera:manifest.update(optional=dict(capabilities=["vk.viewport.request@1"]))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("base","host","key","source","out"):
        parser.add_argument("--"+name,type=Path,required=True)
    parser.add_argument("--directed",action="store_true",help="P8 package-owned camera and travel directors")
    parser.add_argument("--inset",action="store_true",help="Start directed observer with the optional viewport requested")
    args=parser.parse_args()
    if args.inset and not args.directed:parser.error("--inset requires --directed")
    root=args.out.resolve()
    lib=root/"library"
    lib.mkdir(parents=True,exist_ok=False)
    shutil.copyfile(args.base/"library/pal4.base.p4mod",lib/"pal4.base.p4mod")
    trust={"pal4.base":json.loads((args.base/"trust.json").read_bytes())["pal4.base"]}
    for mod,ver,fn,input_dir in (("first_person","0.4.9",observer,"FirstPerson"),("swordflight","1.1.0",flight,"Swordflight/1.1.0")):
        name="beifeng7p."+mod
        project=root/"projects"/name
        (project/"content").mkdir(parents=True)
        resources,opts=fn(project/"content",args.source/input_dir)
        manifest=dict(format=1,id=name,role="extension",version=ver,hostApi="^1.0.0",
              resources=resources,settings={k:dict(type="int",default=d,min=a,max=b) for k,(d,a,b) in opts.items()})
        if args.directed:direct(project,manifest,args.inset)
        write(project/"mod.json",manifest)
        result=run(sys.executable,"-B",MODS/"build.py",project,lib/(name+".p4mod"),"--host",args.host,"--key",args.key)
        trust[name]=result["publicKey"]
        print(name,trust[name])
    write(root/"trust.json",trust)
    write(root/"profile.json",dict(base="pal4.base",enabled=list(trust)[1:]))
    for op in ("apply","replay"):
        state=run(args.host,op,lib,root/"trust.json",root/"profile.json",root/"profile.lock")
        write(root/(op+".json"),state)
        print(op,state["lockSha256"])


if __name__=="__main__":main()
