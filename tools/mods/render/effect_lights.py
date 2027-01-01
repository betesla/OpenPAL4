"""Offline signed battle-effect-only profiles and independent player evidence gate."""
from pathlib import Path
import argparse
import hashlib
import json
import math
import re
import shutil
import subprocess
import sys

HERE=Path(__file__).resolve().parent
MODS=HERE.parent
OWNER="demo.spell"
BASE="pal4.base"

def check(ok,msg):
    if not ok:raise ValueError(msg)

def read(p):return json.loads(p.read_bytes())
def save(p,d):p.write_text(json.dumps(d,ensure_ascii=False,indent=2)+"\n","utf8")
def call(*cmd):
    run=subprocess.run(list(map(str,cmd)),capture_output=True,check=True,timeout=180)
    body=json.loads(run.stdout)
    check(body.get("ok"),"host failed")
    return body["data"]

def build(a):
    check(not a.out.resolve().is_relative_to(MODS.parents[1]),"use a private output folder")
    a.out.mkdir(parents=True,exist_ok=False)
    for tier in ("off","query","raster"):
        dest=a.out/tier
        lib=dest/"library";lib.mkdir(parents=True)
        shutil.copyfile(a.base/"library"/(BASE+".p4mod"),lib/(BASE+".p4mod"))
        trust={BASE:read(a.base/"trust.json")[BASE]}
        enabled=[]
        if tier!="off":
            project=a.out/("source-"+tier)
            shutil.copytree(HERE/"demo.spell",project)
            config=project/"content/points.json"
            doc=read(config)
            doc.update(mode=tier,audit=True)
            for rule in doc["lights"]:
                rule["source"]=a.source
                if a.name:rule["name"]=a.name
                if a.object:rule["object"]=a.object
                if a.anchor:rule["anchor"]=a.anchor
            save(config,doc)
            package=lib/(OWNER+".p4mod")
            info=call(sys.executable,"-B",a.sdk/"build.py",project,package,"--host",a.host,"--key",a.key)
            check(info["id"]==OWNER and hashlib.sha256(package.read_bytes()).hexdigest()==info["digest"],"pack identity")
            trust[OWNER]=info["publicKey"];enabled.append(OWNER)
        save(dest/"trust.json",trust)
        save(dest/"profile.json",dict(base=BASE,enabled=enabled))
        result=call(a.host,"apply",lib,dest/"trust.json",dest/"profile.json",dest/"profile.lock")
        check(result["active"] and result["lock"]["resources"].get("render/light/points")== (OWNER if enabled else None),"unexpected light source")
        print(tier,result["lockSha256"])

def verify_rows(log,cast=False,moving=False,particle=False,relative=False):
    groups={}
    seen=False
    for line in log.splitlines():
        if "points anchor {" in line:
            row=json.loads(line.split("points anchor ",1)[1])
            check(row["combat"] and 0<row["power"]<=16 and row["seconds"]>=0,"unexpected illumination")
            check(all(len(row[k])==3 and all(math.isfinite(v) for v in row[k]) for k in ("position","lamp","root")),"bad source position")
            check(math.dist(row["lamp"],row["position"])<.001,"fixture is no longer attached to emitter")
            if cast and not row["cast"]:continue
            if particle and row["kind"]!="particle":continue
            seen=True
            key=(row["dialog"],row["epoch"],row["slot"],row["object"],row["kind"])
            groups.setdefault(key,[]).append(row)
    check(seen,"missing actual source; a normal attack is not necessarily a spell")
    for key,items in groups.items():
        if len(items)<2:continue
        base=items[0]
        for r in items[1:]:
            if not (r["tick"]>base["tick"] and r["seconds"]>base["seconds"]):continue
            delta=math.dist(r["position"],base["position"])
            if moving and delta<=.01:continue
            deviation=max(math.dist(e["position"],e["root"]) for e in (base,r))
            if relative and deviation<=.01:continue
            return dict(anchor=key,cast=base["cast"] and r["cast"],time=[base["seconds"],r["seconds"]],movement=delta,rootDistance=deviation)
    raise ValueError("no single live object with advancing time and requested movement")

def scan(a):
    groups={}
    for s in a.runtime.read_text("utf8",errors="replace").splitlines():
        if "points candidate {" not in s:continue
        r=json.loads(s.split("points candidate ",1)[1])
        if not r["combat"]:continue
        k=(r["dialog"],r["epoch"],r["slot"],r["kind"],r["object"],r["name"],r["cast"])
        groups.setdefault(k,[]).append(r)
    best=[]
    for k,rows in groups.items():
        first=rows[0]
        later=[r for r in rows[1:] if r["seconds"]>first["seconds"] and r["tick"]>first["tick"]]
        if not later:continue
        distance=max(math.dist(first["position"],r["position"]) for r in later)
        separation=max(math.dist(r["root"],r["position"]) for r in rows)
        best.append(dict(name=k[5],object=k[4],anchor=k[3],cast=k[6],movement=distance,
                         rootDistance=separation,time=[first["seconds"],later[-1]["seconds"]],
                         limited=any(r["limited"] for r in rows)))
    check(best,"no observed battle candidates with advancing task time")
    best.sort(key=lambda r:(r["movement"]>.01,r["cast"],r["anchor"]=="particle",r["movement"]),reverse=True)
    print(json.dumps({"candidatesOnly":best[:32]},ensure_ascii=False,indent=2))

def verify(a):
    sys.path.insert(0,str(MODS/"library/tests"))
    from compare_battle import inspect
    android=a.platform=="android"
    def logs(folder):return ((folder if android else folder/"logs")/"runtime.log",folder/("render-process.log" if android else "stderr.txt"))
    subject=inspect(a.result,a.profile,android)
    control=inspect(a.baseline,a.stock,android)
    for k in ("before","after","source","combatSeed","enemies","rates","victory"):
        check(subject[k]==control[k],"battle comparison: "+k)
    rt,gpu=logs(a.result)
    base_rt,base_gpu=logs(a.baseline)
    check(read(a.profile/"profile.json")["enabled"]==[OWNER] and read(a.stock/"profile.json")["enabled"]==[],"mixed profiles")
    check(read(a.profile/"profile.lock")["resources"]["render/light/points"]==OWNER,"wrong lamp provider")
    check("points mounted" not in base_rt.read_text("utf8",errors="replace") and
          "directional points requested=" not in base_gpu.read_text("utf8",errors="replace"),"control produced point lighting")
    log=rt.read_text("utf8",errors="replace")
    check(("points mounted owner="+OWNER+" ") in log and "points rejected:" not in log,"no valid effect owner")
    proof=verify_rows(log,a.cast,a.moving,a.particle,a.relative)
    last=log.rsplit("points anchor {",1)[-1]
    check("points anchors stopped" in last or re.search(r"points source combat=0 .*count=0\b",last),"missing light release")
    script=MODS/"examples/points/verify.py"
    subprocess.run([sys.executable,"-B",str(script),str(rt),str(gpu),"--mode",a.mode,*(["--cast"] if a.cast else [])],check=True)
    lines=[s for s in gpu.read_text("utf8",errors="replace").splitlines() if "directional points requested=" in s]
    shader="rayQueryEXT" if a.mode=="query" else "raster"
    rows=[dict(re.findall(r"([A-Za-z]+)=([^ ]+)",s)) for s in lines if "shader="+shader in s]
    counters=[r for r in rows if int(r.get("pointContributions",0))>0 and int(r.get("draws",0))>0]
    if a.mode=="query":
        check(any(int(r.get("pointQueries",0))>0 for r in counters),"no active hardware traversal")
    elif not counters:
        check(a.allow_submit_only and any("gpu=unavailable" in s for s in lines),"no measured light contribution")
    proof.update(platform=a.platform,mode=a.mode,lock=subject["lock"],gpu="measured" if counters else "submission only")
    save(a.result/"effect-lights.json",proof)
    print(proof)

if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    sub=cli.add_subparsers(required=True)
    p=sub.add_parser("build")
    for k in ("base","sdk","host","out","key"):p.add_argument("--"+k,type=Path,required=True)
    p.add_argument("--source",choices=["battleEffect","cast"],default="battleEffect")
    for k in ("name","object","anchor"):p.add_argument("--"+k)
    p.set_defaults(fn=build)
    p=sub.add_parser("scan")
    p.add_argument("runtime",type=Path)
    p.set_defaults(fn=scan)
    p=sub.add_parser("verify")
    for k in ("stock","baseline","profile","result"):p.add_argument("--"+k,type=Path,required=True)
    p.add_argument("--mode",choices=["query","raster","fallback"],required=True)
    p.add_argument("--platform",choices=["windows","android"],required=True)
    for k in ("cast","moving","particle","relative","allow-submit-only"):p.add_argument("--"+k,action="store_true")
    p.set_defaults(fn=verify)
    a=cli.parse_args()
    a.fn(a)
