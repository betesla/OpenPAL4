"""Build signed global-render fixtures from an existing pal4.base and verify VK review."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

HERE=Path(__file__).resolve().parent
TOOLS=HERE.parent
sys.path.insert(0,str(TOOLS))
from render.verify import run as review, displays


def write(path,value):path.write_text(json.dumps(value,indent=2),encoding="utf-8")
def build(project, destination, key, host, clang):
    args=[sys.executable,"-B",str(TOOLS/"build.py"),str(project),str(destination),"--key",str(key),"--host",str(host)]
    if clang:args.extend(["--clang",str(clang)])
    p=subprocess.run(args,capture_output=True,text=True,timeout=120)
    if p.returncode:raise RuntimeError(p.stderr or p.stdout)
    result=json.loads(p.stdout)
    if not result.get("ok"):raise RuntimeError("package signing failed")
    return result["data"]["publicKey"]


def prepare(args):
    source=args.source.resolve(strict=True); trust=json.loads((source/"trust.json").read_bytes())
    base=source/"library"/"pal4.base.p4mod"
    if not base.is_file() or "pal4.base" not in trust:raise ValueError("source must contain signed pal4.base")
    root=args.output.resolve();root.mkdir(parents=True,exist_ok=False)
    projects=root/"projects";projects.mkdir();artifacts=root/"artifacts";artifacts.mkdir()
    names=["demo.wet","demo.lighting","demo.altlight","demo.renderpolicy","demo.must"]
    for name in names:
        project=projects/name;project.mkdir()
        if name in ("demo.wet","demo.lighting"):
            shutil.copytree(HERE/name,project,dirs_exist_ok=True)
            continue
        if name=="demo.altlight":
            glsl=(HERE/"demo.lighting/shaders/lighting.glsl").read_text(encoding="utf-8")
            key="shader/lighting-alt";content="stage.glsl"
        elif name=="demo.must":
            glsl=(HERE/"demo.wet/shaders/wet.glsl").read_text(encoding="utf-8")
            glsl=glsl.replace("capability=fragment required=false","capability=derivatives required=true")
            key="shader/must";content="stage.glsl"
        else:
            glsl=json.dumps({"scope":"global","lighting":"shader/lighting"});key="render/selection";content="selection.json"
        content=("shaders/" if key.startswith("shader/") else "content/")+content
        (project/content).parent.mkdir()
        (project/content).write_text(glsl,encoding="utf-8")
        write(project/"mod.json",{"format":1,"id":name,"version":"1.0.0","role":"extension","hostApi":"^1.0.0",
                                  "requires":{"packages":{"pal4.base":"^1.0.0"}},"resources":{key:content}})
    keys={"pal4.base":trust["pal4.base"]}
    for name in names:keys[name]=build(projects/name,artifacts/(name+".p4mod"),args.key,args.host,args.clang)
    for name,enabled in [("global",names[:-1]),("required",names)]:
        dest=root/"sets"/name;lib=dest/"library";lib.mkdir(parents=True)
        shutil.copyfile(base,lib/"pal4.base.p4mod")
        for item in enabled:shutil.copyfile(artifacts/(item+".p4mod"),lib/(item+".p4mod"))
        write(dest/"trust.json",{item:keys[item] for item in ["pal4.base",*enabled]})
        write(dest/"profile.json",{"base":"pal4.base","enabled":enabled})
        result=subprocess.run([str(args.host),"plan",str(lib),str(dest/"trust.json"),str(dest/"profile.json")],
                              capture_output=True,text=True,check=True,timeout=120)
        plan=json.loads(result.stdout)
        if not plan.get("ok"):raise RuntimeError("signed render plan failed")
        write(dest/"plan.json",plan["data"])
    return root


def verify(args,root):
    args.sets=root/"sets";args.output=root/"review";args.output.mkdir()
    evidence={}
    for name in ("global","global-low"):
        cold=review(args,name,"cold");warm=review(args,name,"reopen")
        for r in (cold,warm):
            actual=r["global"]
            if actual["installedKey"]!=actual["expectedKey"] or actual["lighting"]!="shader/lighting" or actual["pixels"]<=0:
                raise RuntimeError("global player program not visibly installed")
            if not any("shader/lighting-alt replaced" in reason for reason in r["disabled"]):raise RuntimeError("lighting selection not honored")
            if name.endswith("-low") and not any("shader/lighting needs" in reason for reason in r["disabled"]):raise RuntimeError("optional capability fallback absent")
        if cold["images"]!=warm["images"]:raise RuntimeError("global cold/reopen pixels differ")
        evidence[name]={"cold":cold,"reopen":warm}
    # Required derivative missing must fail the candidate before a verified review.
    logs=root/"required-rejection";logs.mkdir();private=logs/"private";private.mkdir()
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_","VK_","SDL_"))}
    env.update(PAL4_TEST_DISPLAY="1",PAL4_MOD_Q01_REVIEW="1",PAL4_VK_MOD_CAPS="fragment",PAL4_MOD_ROOT=str(args.sets/"required"))
    command=[str(args.exe),"--hidden","--data",str(args.data),"--save-root",str(private),"--logs",str(logs),
             "--width","800","--height","600","--scene-samples","0","--audio-backend","null"]
    monitors=displays()
    result=subprocess.run(command,env=env,capture_output=True,text=True,timeout=240)
    output=result.stdout+result.stderr
    (logs/"process.log").write_text(output,encoding="utf-8")
    if result.returncode==0 or "module.required" not in output:raise RuntimeError("missing required capability did not reject")
    evidence["required"]={"returncode":result.returncode,"diagnostic":"module.required","verified":False,"monitors":monitors}
    write(root/"evidence.json",evidence)
    return evidence


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source",type=Path,required=True,help="Signed official profile containing pal4.base")
    for name in ("host","key","output"):p.add_argument("--"+name,type=Path,required=True)
    p.add_argument("--clang",type=Path);p.add_argument("--exe",type=Path);p.add_argument("--data",type=Path)
    a=p.parse_args()
    if bool(a.exe)!=bool(a.data):p.error("--exe and --data must be supplied together")
    root=prepare(a);print(json.dumps({"prepared":str(root)},ensure_ascii=False),flush=True)
    if a.exe:verify(a,root);print(json.dumps({"evidence":str(root/"evidence.json")}),flush=True)
if __name__=="__main__":main()
