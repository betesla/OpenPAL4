"""Package, verify, resolve and cold replay the two VK experiments in an isolated library."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE=Path(__file__).resolve().parent
MODS=HERE.parents[1]


def run(*args):
    result=subprocess.run(args,capture_output=True,timeout=90)
    if result.returncode:
        raise SystemExit((result.stderr or result.stdout).decode("utf8","replace")[:1800])
    return result.stdout


def write(path,data):
    path.write_text(json.dumps(data,indent=2,ensure_ascii=False)+"\n",encoding="utf8")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for option in ("host","sdk","base","out"):
        parser.add_argument("--"+option,type=Path,required=True)
    opts=parser.parse_args()
    root=opts.out.resolve()
    if root.is_relative_to(opts.base.resolve()) or opts.base.resolve().is_relative_to(root):
        raise SystemExit("Output must be independent from the installed base")
    lib=root/"library"
    lib.mkdir(parents=True,exist_ok=True)
    key=root/"private.pem"
    if not key.exists():
        run("node",MODS/"sign.cjs","keygen",key)
    base=opts.base/"library/pal4.base.p4mod"
    shutil.copyfile(base,lib/base.name)
    trust={"pal4.base":json.loads((opts.base/"trust.json").read_bytes())["pal4.base"]}
    sdk=json.loads((opts.sdk/"functions.json").read_bytes())
    for name,fields in {
        "GameCameraPose":{"eye":"std::array<float,3>","target":"std::array<float,3>","forward":"std::array<float,3>"},
        "ChapterWorldMap":{"threshold_":"float","travel_":"std::array<float,2>"},
        "ChapterWorldMapView":{"flying":"bool"},
    }.items():
        actual={f["name"]:f for f in sdk["types"]["pal4::portable::"+name]["fields"]}
        for field,kind in fields.items():
            if actual[field]["type"]!=kind or (field=="eye" and not actual[field]["writable"]):
                raise ValueError("SDK field drift: "+name+"."+field)
    known={}
    for row in sdk["functions"]:
        if set(row["platforms"])!={"windows","android"} or row.get("retired"):continue
        for target in [*row["sites"].values(),row.get("frame")]:
            if target:known[target["target"]]=target["fingerprint"]
    expected={}
    results={}
    for folder in ("first_person","swordflight"):
        project=HERE/folder
        doc=json.loads((project/"mod.json").read_bytes())
        name=doc["id"]
        for row in doc["hooks"]:
            if known.get(row["target"])!=row["fingerprint"]:raise ValueError("SDK drift: "+row["target"])
            expected.setdefault(row["target"],[]).append(row["phase"])
        archive=lib/(name+".p4mod")
        status=json.loads(run(sys.executable,"-B",MODS/"build.py",project,archive,
                              "--host",opts.host,"--key",key))["data"]
        trust[name]=status["publicKey"]
        results[name]=dict(sha256=hashlib.sha256(archive.read_bytes()).hexdigest(),handlers=len(doc["hooks"]))
    write(root/"trust.json",trust)
    write(root/"profile.json",dict(base="pal4.base",enabled=list(results)))
    for op in ("apply","replay"):
        result=json.loads(run(opts.host,op,lib,root/"trust.json",root/"profile.json",root/"profile.lock"))
        if not result["ok"]:raise ValueError(result)
        write(root/(op+".json"),result["data"])
    lock=json.loads((root/"profile.lock").read_bytes())
    for target,phases in expected.items():
        for phase in phases:
            if not lock["hooks"][target].get(phase):raise ValueError((target,phase))
    write(root/"result.json",results)
    print(json.dumps(results))
    frames=json.loads(run("node",HERE/"frames.cjs",lib))
    write(root/"frames.json",frames)
    print(json.dumps(frames))


if __name__=="__main__":main()
