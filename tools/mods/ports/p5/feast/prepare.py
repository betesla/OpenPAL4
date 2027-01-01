"""Build a private signed multi-actor venue from the P-256 verified local RW archives."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parents[1]/"events"))
from port import Release, Project, write, TOOLS, sha
from dance import animation

OWNER="local.feastlive"
CAST=[(1,"DHS",140),(2,"DML",172),(3,"DTH",133),(4,"DZY",136),(19,"CBG",146)]


def build(args):
    root=args.out.resolve()
    root.mkdir(parents=True)
    lib=root/"library"
    lib.mkdir()
    p=Project(root,OWNER)
    show,cast=Release(args.releases,"stage"),Release(args.releases,"cast")
    test=args.test
    # Anchor the acceptance scene at the current player; only the normal Q04
    # version uses the original stage centre and the full published price.
    x,y,z=(0,0,0) if test else (-66,-38.88,-45)
    def pos(dx,dz,yaw=0):
        return [[0,x+dx,y,z+dz,yaw]]
    actors=[dict(id="host",model="308",path=pos(-136,40),clips=[dict(at=0,clip="C01",loop=True)]),
            dict(id="sign",object="M001",path=pos(132,40))]
    for i in range(4):
        actors.append(dict(id=f"seat{i+1}",model="101",path=pos((-1 if i%2==0 else 1)*38,160 if i<2 else -160,180 if i<2 else 0),
                           clips=[dict(at=0,clip="C10",loop=True)]))
    pool=[]
    tracks=[]
    for index,model,bones in CAST:
        code=model.lower()
        prefix=f"vfs/scene-assets/{OWNER}/{code}/"
        folder=f"gamedata/PALActor/{model}/"
        p.add(prefix+"model.dff",cast.get(folder+model+".dff"))
        for name in sorted(cast.files):
            if name.startswith(folder) and name.endswith(".png"):
                p.add(prefix+"textures/"+name.split("/")[-1].lower(),cast.get(name))
        anm,duration=animation(show.get(f"gamedata/DanceBank/{index}_2.dma"),expected_bones=bones)
        if args.broken and index==19:
            anm=anm[:-36] # negative fixture: valid signature but unusable track
        p.add(prefix+"clips/dance.anm",anm)
        tracks.append(dict(model=model,index=index,bones=bones,duration=duration,sha256=sha(anm)))
        actors.append(dict(id=code,model="asset:"+code,path=pos(0,0),clips=[dict(at=0,clip="dance",offset=26 if test else 0)]))
        pool.append(dict(id=code,price=10 if test else (800 if index==19 else 1000)))
    options=[("npc",1,"月桂"),("seat",1,"席一"),("seat",2,"席二"),("seat",3,"席三"),("seat",4,"席四"),
             ("prop",1,"置物"),("prop",0,"收物"),("cast",1,"独舞"),("cast",3,"三人"),("cast",5,"五人"),
             ("reserve",1,"预留"),("confirm",1,"开舞"),("cancel",1,"撤销"),("tip",1,"赏十"),
             ("view",1,"席间"),("view",0,"舞台"),("stop",1,"离席")]
    if args.audio:
        if not test or args.broken:
            raise ValueError("Speech probe is for the private acceptance scene only")
        options.extend([("pause",1,"暂停"),("seek",1100,"定位"),("resume",1,"继续")])
        p.add("vfs/scene-audio/"+OWNER+"/speech.mp3",args.audio.read_bytes())
        p.add("media/track/banquet",dict(schema=1,
              expressions=[dict(start=1250,end=2100,actor=pool[0]["id"],clip="dance")],
              subtitles=[dict(start=1100,end=2400,text="试音")],
              markers=[dict(at=1000,name="intro"),dict(at=2500,name="finale")]))
    controls={op:"venue_"+op for op,_,_ in options}
    buttons=[dict(type="button",id="b"+str(i),text=t,action=controls[op],value=v,
                  x=6+(i%3)*57,y=65+45*(i//3),width=54,height=41)
             for i,(op,v,t) in enumerate(options)]
    p.add("ui/panels/venue",dict(format=1,id="venue",controls=buttons))
    p.add("economy/venue/"+OWNER,dict(schema=1,maxDebit=5000))
    p.add("scene/banquet",dict(**({"audio":"speech"} if args.audio else {}),schema=1,map="M01/1" if test else "Q04/CN11",absolute=not test,
          duration=4 if test else min(t["duration"] for t in tracks),controls=controls,
          actors=actors,camera=[[0,x,y+75,z+300,x,y+38,z]],interaction=dict(npc="host",prop="sign",
          seats=[f"seat{i+1}" for i in range(4)],cast=pool,tip=10,gap=39)))
    p.manifest["provides"]["ui.actions"]=dict(version="1.0.0",multi=True,methods=list(controls.values()))
    ts="function init():number{return 0;}\n"
    for op,handler in controls.items():
        expr="n===1?2:n===3?13:n===5?31:-1" if op=="cast" else "n"
        ts+=f"function {handler}(n:number):number{{return {expr};}}\n"
    p.save(ts)
    public=subprocess.check_output(["node",TOOLS/"sign.cjs","public",args.key]).decode().strip()
    subprocess.run([sys.executable,"-B",TOOLS/"build.py",root/OWNER,lib/(OWNER+".p4mod"),
                    "--host",args.host,"--key",args.key],check=True,stdout=subprocess.DEVNULL)
    shutil.copyfile(args.base/"library/pal4.base.p4mod",lib/"pal4.base.p4mod")
    write(root/"trust.json",{"pal4.base":json.loads((args.base/"trust.json").read_bytes())["pal4.base"],OWNER:public})
    write(root/"profile.json",dict(base="pal4.base",enabled=[OWNER]))
    write(root/"source.json",dict(test=test,broken=args.broken,tracks=tracks,stage=show.receipt,cast=cast.receipt))
    print(root,public)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for option in ("out","releases","base","key","host"):
        parser.add_argument("--"+option,type=Path,required=True)
    parser.add_argument("--audio",type=Path,help="private, supplied nonmusical spoken MP3 test clip")
    parser.add_argument("--test",action="store_true")
    parser.add_argument("--broken",action="store_true")
    build(parser.parse_args())
