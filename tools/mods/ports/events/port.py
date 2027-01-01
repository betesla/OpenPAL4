"""Private extraction; no network, no execution of release code or raw game scripts."""
import argparse
import ast
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import zipfile

from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils

from dance import animation, camera

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parents[1]
REV = "007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22"
KEY = "b31e6e077eace6cd1d2460587124428a08ad6ea9929cb2640d587d93efbc163483f0177af6da5818313bad5fbae5a68d00035575a79c9f4d6720f4adb44daa7b"
DREAM, FEAST, STAGE = "local.dreamtrial", "local.feast", "local.feaststage"
sha = lambda b: hashlib.sha256(b).hexdigest()


def js(value):
    return json.dumps(value, ensure_ascii=False, separators=(",",":"), allow_nan=False)


def write(file, value):
    file.write_text(js(value),encoding="utf8")


class Release:
    def __init__(self, folder, name):
        package = f"beifeng7p.dance_{name}"
        self.archive = zipfile.ZipFile(folder/f"{package}-1.2.8.p4mod.zip")
        if len(set(self.archive.namelist())) != len(self.archive.namelist()):
            raise ValueError("Duplicate archive entries")
        manifest = self.archive.read("mod.json")
        sig = self.archive.read("mod.sig")
        key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), bytes.fromhex("04"+KEY))
        key.verify(utils.encode_dss_signature(int.from_bytes(sig[:32],"big"), int.from_bytes(sig[32:],"big")),
                   manifest, ec.ECDSA(hashes.SHA256()))
        pinned = {"stage":"5fd3947413fb391e4eb746fcc81c7f0c89dd7e99adfe6f7a92781d51755c99b6",
                  "cast":"fc1f2fbc1cb3e4eb7b16127be86ce3a896191c09e1fb09da045b1cfb833a7c49"}
        if sha(manifest) != pinned[name]:
            raise ValueError("Expected local 1.2.8 two-archive edition")
        doc = json.loads(manifest)
        if doc["id"] != package or doc["version"] != "1.2.8":
            raise ValueError(package)
        self.files = {i["path"]: i for i in doc["files"]}
        self.receipt = dict(id=package, manifest=sha(manifest), members={})

    def get(self, path):
        if not path.endswith((".cam",".dma",".dff",".png",".cs")):
            raise ValueError(path)
        row = self.files[path]
        if self.archive.getinfo(path).file_size != row["size"] or row["size"] > 8<<20:
            raise ValueError("Size: "+path)
        data = self.archive.read(path)
        if sha(data) != row["sha256"]:
            raise ValueError("Digest: "+path)
        self.receipt["members"][path] = sha(data)
        return data


class Project:
    def __init__(self, root, name):
        self.dir = root/name
        (self.dir/"content").mkdir(parents=True)
        (self.dir/"src").mkdir()
        self.manifest = dict(format=1,id=name,role="extension",version="0.1.0",hostApi="^1.0.0",
                             requires=dict(packages={"pal4.base":"^1.0.0"}),entry="src/main.ts",
                             resources={},provides={})

    def add(self,key,data):
        if key in self.manifest["resources"]:
            raise ValueError(key)
        data = data if isinstance(data,bytes) else js(data).encode()
        member = "content/"+sha(data)+".bin"
        (self.dir/member).write_bytes(data)
        self.manifest["resources"][key] = member

    def service(self,method,inputs,initial):
        contract = dict(input={"op":"string",**{k+"?":v for k,v in inputs.items()}},output="json",
                        state=dict(version="1.0.0",schema="json",initial=initial))
        self.manifest["provides"][self.manifest["id"]] = dict(version="1.0.0",multi=False,structured={method:contract})

    def save(self,ts):
        write(self.dir/"mod.json",self.manifest)
        (self.dir/"src/main.ts").write_text(ts,encoding="utf8")


def literal(file, target):
    # Read only the named data and its earlier literal constants, never import a mod.
    known = {}
    class Resolve(ast.NodeTransformer):
        def visit_Name(self,node):
            return known.get(node.id,node)
    for line in ast.parse(file).body:
        if isinstance(line,ast.Assign) and isinstance(line.targets[0],ast.Name):
            name = line.targets[0].id
            known[name] = Resolve().visit(line.value)
            if name == target:
                return ast.literal_eval(known[name])
    raise ValueError(target)


def trial(out,source):
    p = Project(out,DREAM)
    read = lambda name: source("dream_trial",name)
    texts = [read(f+".cs.inc").decode("utf8") for f in ("briefing","scene_entry")]
    lines = json.loads(read("voice/lines.json"))
    voices = {i["text"]:i["file"] for i in lines}
    entries = []
    for part,text in enumerate(texts):
        p.add(f"events/dream/part{part}.cs.inc", text.encode())
        portrait = shot = ""
        for m in re.finditer(r'gi(Talk|SetPortrait|CameraRunSingle)\("([^"]+)"',text):
            kind,val = m.groups()
            if kind=="CameraRunSingle":
                shot = val
            elif kind=="SetPortrait":
                portrait = val
            else:
                name = voices[val]
                if not re.fullmatch(r"dtrial_[a-z0-9_]+\.mp3",name):
                    raise ValueError(name)
                key = "events/dream/voice/"+name
                p.add(key,read("voice/audio/"+name))
                entries.append(dict(text=val,voice=key,portrait=portrait,shot=shot))
        if not part:
            room = len(entries)
    if len(entries)!=62 or len(voices)!=62 or "maze_var2 >= 99" not in texts[0]:
        raise ValueError("Unexpected wine script")
    fight = room + texts[1].split('giStartCombat("M04");')[0].count("giTalk(")
    if fight != len(entries)-3:
        raise ValueError("Unexpected victory branch")
    for name in ("DTRA","DTRB","DTRC","DTRD","DTC_2","DTC_3","DTR_2","DTR_3"):
        p.add(f"events/dream/art/{name.lower()}.png",read(f"appearance/{name}.png"))
    cameras = read("camera.py")
    p.add("events/dream/cameras",dict(shots=literal(cameras,"SHOTS"),moves=literal(cameras,"MOVES")))
    rows = literal(read("deity_boss.py"),"TRIAL_ROWS")
    p.service("trial",dict(jars="u32",leader="u32",winePassed="bool",victory="bool"),dict(phase="idle"))
    p.save(f"const roomStart={room},battleStart={fight};\nconst dialogue={js(entries)};\nconst trialRows={js(rows)};\n"+
           (HERE/"trial.ts").read_text("utf8"))


def feast(out,source):
    p = Project(out,FEAST)
    rows = list(csv.reader(source("dance_stage","cast.csv").decode("utf-8-sig").splitlines()))[1:]
    roster = []
    for index,code,alias,name,*_ in rows:
        family = {"108":"慕容紫英","玄霄·变身":"玄霄","狐三太爷":"狐三大爷"}.get(name,name)
        if code=="108":
            name = "紫英·别装"
        elif name==code:
            name = "客人·"+code
        price = (1000 if family in ("云天河","韩菱纱","柳梦璃","慕容紫英") else
                 800 if family in ("玄霄","夙玉","九天玄女") else
                 500 if family in ("夙瑶","青阳","重光","云天青") else
                 300 if code.startswith("2") or code in ("B18","B09") else
                 200 if code[0] in "45B" else 100 if code in ("308","310","312","325") else
                 10 if name.startswith("客人") else 50)
        roster.append(dict(id=int(index),code=code,alias=alias,name=name,family=family,price=price))
    if [r["id"] for r in roster]!=list(range(1,161)) or roster[1]["alias"]!="DML":
        raise ValueError("Cast numbering")
    p.add("events/feast/cast",roster)
    p.service("feast",dict(seed="u32",id="u32",song="u32",gold="u32"),
              dict(playing=False,chosen=[],bag=[],line=[],tips=0))
    p.save("const cast="+js(roster)+";\n"+(HERE/"feast.ts").read_text("utf8"))


def stage(out,folder,test_map):
    show, cast = Release(folder,"stage"), Release(folder,"cast")
    p = Project(out,STAGE)
    p.manifest["version"] = "0.2.0"
    prefix = "vfs/scene-assets/"+STAGE+"/dml/"
    p.add(prefix+"model.dff",cast.get("gamedata/PALActor/DML/DML.dff"))
    for i in range(1,5):
        p.add(prefix+f"textures/dml_{i}.png",cast.get(f"gamedata/PALActor/DML/DML_{i}.png"))
    controls = []
    methods = []
    tracks = []
    for i in range(5):
        clip = f"solo{i+1}"
        raw,seconds = animation(show.get(f"gamedata/DanceBank/2_{i}.dma"))
        p.add(prefix+"clips/"+clip+".anm",raw)
        cam = show.get(f"gamedata/editData/scene/Q04/CN11/V0{i}.cam")
        keys = camera(cam,seconds)
        handlers = {op:f"{op}{i}" for op in ("play","stop")}
        methods.extend(handlers.values())
        p.add(f"scene/feast{i}",dict(schema=1,map="Q04/CN11",duration=seconds,absolute=True,
              controls=handlers,camera=keys,actors=[dict(id="solo",model="asset:dml",path=[[0,-66,-38.88,-45,0]],
                                                        clips=[dict(at=0,clip=clip)])]))
        for j,op in enumerate(("play","stop")):
            method=handlers[op]
            controls.append(dict(type="button",id=method,text=("舞" if not j else "停")+str(i+1),action=method,
                                 value=0,x=12+58*j,y=135+48*i,width=54,height=44))
        tracks.append(dict(clip=clip,duration=seconds,keys=len(keys),anm=sha(raw)))
    if test_map:
        # Only the optional acceptance archive starts an actor outside its original venue.
        # The clips, skeleton, and textures are the same signed bytes as the manual scenes.
        p.add("scene/assetcheck",dict(schema=1,map=test_map,autoStart=True,duration=5.5,
              camera=[[0,0,57,165,0,42,0]],actors=[
                  dict(id="probe",model="asset:dml",path=[[0,0,0,0,0]],
                       clips=[dict(at=i,clip=t["clip"],offset=26) for i,t in enumerate(tracks)])]))
    p.add("ui/panels/feast",dict(format=1,id="feast",controls=controls))
    p.manifest["provides"]["ui.actions"] = dict(version="1.0.0",multi=True,methods=methods)
    p.save("function init():number{return 0;}\n"+"".join(f"function {m}(n:number):number{{return n;}}\n" for m in methods))
    write(out/"stage.json",dict(inputs=[show.receipt,cast.receipt],tracks=tracks,testMap=test_map))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("repo","releases","out","base","host"):
        parser.add_argument("--"+name,type=Path,required=True)
    parser.add_argument("--test-map", help="private acceptance only, e.g. M01/1")
    parser.add_argument("--outfit",type=Path,help="prior outfit generation containing library and trust.json")
    parser.add_argument("--key",type=Path,help="reuse the same private test author")
    parser.add_argument("--build-only",action="store_true",help="sign before an updated native plan reader is available")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True)
    def source(package,file):
        path = "source/content/beifeng7p."+package+"/"+file
        return subprocess.check_output(["git","-C",args.repo,"show",REV+":"+path])
    trial(out,source)
    feast(out,source)
    stage(out,args.releases,args.test_map)
    lib = out/"library"
    lib.mkdir()
    shutil.copyfile(args.base/"library/pal4.base.p4mod",lib/"pal4.base.p4mod")
    key = args.key or out/"private.pem"
    public = subprocess.check_output(["node",TOOLS/"sign.cjs","public" if args.key else "keygen",key]).decode().strip()
    trust = {"pal4.base":json.loads((args.base/"trust.json").read_bytes())["pal4.base"]}
    enabled = [DREAM,FEAST,STAGE]
    for name in enabled:
        subprocess.run([sys.executable,"-B",TOOLS/"build.py",out/name,lib/(name+".p4mod"),
                        "--host",args.host,"--key",key],check=True,stdout=subprocess.DEVNULL)
        trust[name] = public
    if args.outfit:
        authors = json.loads((args.outfit/"trust.json").read_bytes())
        for name in ("local.lm107_106","local.lm107_107","local.lm107_106j15","local.lm107_106j16_j17"):
            trust[name] = authors[name]
            enabled.append(name)
            shutil.copyfile(args.outfit/"library"/(name+".p4mod"),lib/(name+".p4mod"))
    write(out/"trust.json",trust)
    write(out/"profile.json",dict(base="pal4.base",enabled=enabled))
    if not args.build_only:
        subprocess.run([sys.executable,"-B",HERE/"verify.py",args.host,out],check=True)


if __name__ == "__main__":
    main()
