"""Build separate interactive and deterministic exercise libraries; no game assets."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE=Path(__file__).resolve().parent
MODS=HERE.parents[2]


def save(path,obj):
    path.write_text(json.dumps(obj,indent=2,ensure_ascii=False)+"\n","utf8")


def command(*args):
    p=subprocess.run(args,capture_output=True,timeout=120)
    if p.returncode:raise RuntimeError((p.stderr or p.stdout).decode("utf8","replace")[:900])
    return json.loads(p.stdout)["data"]


def documents(automatic):
    name="example.flightcheck" if automatic else "example.control"
    caps=["vk.scene.control@1","vk.scene.ray@1","vk.scene.navigation@1","vk.scene.flight@1","vk.input.action@1"]
    mod=dict(format=1,id=name,role="extension",version="1.0.0",hostApi="^1.0.0",entry="src/main.ts",
             requires=dict(capabilities=caps),resources={"control/scene":"content/control.json"},
             provides={"scene.control":dict(version="1.0.0",multi=True,
                 structured=dict(director=dict(input="json",output="json")))})
    bindings=[dict(id="fly",key="T",touch=[.84,.25,.13,.075],label="[ T Fly ]"),
              dict(id="cancel",key="T",shift=True,touch=[.84,.33,.13,.075],label="[ Reset ]"),
              dict(id="up",key="Q",touch=[.84,.41,.13,.075],label="[ Q + ]"),
              dict(id="down",key="E",touch=[.84,.49,.13,.075],label="[ E - ]"),
              dict(id="mode",key="F",touch=[.84,.57,.13,.075],label="[ F Aim ]")]
    control=dict(schema=1,director="director",flight=True,pointer=True,bindings=bindings)
    code="const exercise:boolean="+json.dumps(automatic)+";\n"+(HERE/"director.ts").read_text("utf8")
    return mod,control,code


def build(args,automatic):
    root=args.out/("exercise" if automatic else "manual")
    lib=root/"library"
    lib.mkdir(parents=True,exist_ok=False)
    source=root/"project"
    (source/"content").mkdir(parents=True)
    (source/"src").mkdir()
    mod,control,code=documents(automatic)
    save(source/"mod.json",mod)
    save(source/"content/control.json",control)
    (source/"src/main.ts").write_text(code,"utf8")
    shutil.copyfile(args.base/"library/pal4.base.p4mod",lib/"pal4.base.p4mod")
    trust={"pal4.base":json.loads((args.base/"trust.json").read_bytes())["pal4.base"]}
    name=mod["id"]
    trust[name]=command(sys.executable,"-B",MODS/"build.py",source,lib/(name+".p4mod"),
                        "--key",args.key,"--host",args.host)["publicKey"]
    save(root/"trust.json",trust)
    save(root/"profile.json",dict(base="pal4.base",enabled=[name]))
    for op in ("apply","replay"):
        reply=command(args.host,op,lib,root/"trust.json",root/"profile.json",root/"profile.lock")
        if op=="apply":
            digest=reply["lockSha256"]
            save(root/"apply.json",reply)
        elif digest!=reply["lockSha256"]:raise RuntimeError("replay changed lock")
    print(root,digest)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("base","host","key","out"):parser.add_argument("--"+key,type=Path,required=True)
    opts=parser.parse_args()
    build(opts,False)
    build(opts,True)
