"""SDK award challenge: actual sealed M01 battles, no fake results or player slots."""
import argparse
import copy
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from compare_battle import inspect, read, require

MODS = Path(__file__).resolve().parents[2]
ROOT = MODS.parents[1]
SOURCE = "4cd96e5c27d1426296156027511984abeaee573a5eb0f3e3669409f4e7760317"
DEMO = "demo.award"
BASE = "pal4.base"


def digest(path):
    with path.open("rb") as f:
        h = sha256()
        for chunk in iter(lambda:f.read(1024*1024), b""):
            h.update(chunk)
    return h.hexdigest()


def save(path, obj):
    with path.open("x", encoding="utf8") as f:
        json.dump(obj, f, sort_keys=True, separators=(",",":"))


def fresh(path):
    require(not path.resolve().is_relative_to(ROOT), "external output required")
    path.mkdir(parents=True,exist_ok=False)


def sealed(a, name):
    path = a.seal / name
    require(digest(path)==read(a.seal/"seal.json")["files"][name]["sha256"],"not sealed: "+name)
    return path


def check_profile(profile, demo):
    lock = read(profile/"profile.lock")
    enabled = [DEMO] if demo else []
    require(read(profile/"profile.json")==dict(base=BASE,enabled=enabled),"wrong selection")
    require(lock["base"]==BASE and not lock.get("degraded") and
            lock["packages"][BASE]["version"]=="1.9.0" and
            set(lock["packages"])=={BASE,*enabled}, "unexpected package plan")
    require(bool(lock.get("saveBranch"))==demo and "saveRouter" not in lock,"wrong campaign")
    for package,row in lock["packages"].items():
        require(digest(profile/"library"/(package+".p4mod"))==row["digest"],"wrong package")
    if demo:
        for method,fn in [("awardCount","doubleLoot"),("awardEligibility","noExperience")]:
            key = "@service/pal4.rules.award::"+method+"(json)->json"
            require(lock["hooks"][key]["replace"]==[DEMO+"/"+fn], "rule not active: "+method)


def prepare(a):
    host = sealed(a,"windows/pal4_mod.exe")
    archive = sealed(a,"author/sdk.zip")
    base = a.official/"library/pal4.base.p4mod"
    require(read(a.official/"profile.lock")["packages"][BASE]==
            dict(version="1.9.0",digest=digest(base)), "expected official 1.9.0")
    trust = {BASE:read(a.official/"trust.json")[BASE]}
    fresh(a.profiles)
    with TemporaryDirectory(dir=a.profiles) as tmp, ZipFile(archive) as sdk:
        # Avoid old unpacked tools, source overrides and any SDK-side key.
        work = Path(tmp)
        for name in sdk.namelist():
            if name.startswith(("tools/","samples/combat/demo.award/","vendor/node_modules/typescript/")):
                require("\\" not in name and ":" not in name and ".." not in name.split("/"), "unsafe SDK")
                sdk.extract(name,work)
        project = work/"samples/combat/demo.award"
        for name in ("mod.json","src/main.ts"):
            require((project/name).read_bytes()==(MODS/"combat"/DEMO/name).read_bytes(),"stale SDK")
        key = work/"test.pem"
        pub = subprocess.check_output(["node",work/"tools/sign.cjs","keygen",key],text=True).strip()
        for label,demo in (("stock",False),("demo",True)):
            root = a.profiles/label
            library = root/"library"
            library.mkdir(parents=True)
            shutil.copyfile(base, library/base.name)
            if demo:
                subprocess.run([sys.executable,"-B",work/"tools/build.py",project,library/(DEMO+".p4mod"),
                                "--host",host,"--key",key],check=True,timeout=120,
                               env=dict(os.environ,NODE_PATH=str(work/'vendor/node_modules')))
                trust[DEMO] = pub
            save(root/"trust.json",trust)
            save(root/"profile.json",dict(base=BASE,enabled=[DEMO] if demo else []))
            subprocess.run([host,"apply",library,root/"trust.json",root/"profile.json",
                            root/"profile.lock"],check=True,timeout=60)
            check_profile(root,demo)
    save(a.profiles/"receipt.json",dict(seal=digest(a.seal/"seal.json"),
         locks={k:digest(a.profiles/k/"profile.lock") for k in ("stock","demo")}))


def verify(rows):
    stock = rows["stock"]
    require(rows["restore"]==stock,"unloaded sample diverged")
    require(stock["combatSeed"]==1 and stock["source"]==SOURCE and
            stock["enemies"]==[[2501,30]]*2, "wrong fight")
    before,after = stock["before"],stock["after"]
    start, = before["players"]
    end, = after["players"]
    require((start["role"],start["hp"],start["rage"],start["experience"],before["money"])==
            (1001,197,60,90,60),"wrong initial state")
    require((end["role"],end["hp"],end["rage"],end["experience"],after["money"])==
            (1001,176,73,120,80),"stock combat changed")
    items = dict(before["items"])
    items[3175] += 1
    require(dict(after["items"])==items and len(items)==len(after["items"]), "unexpected stock items")
    expected = copy.deepcopy(stock)
    require(stock["lock"]!=rows["demo"]["lock"],"branch unchanged")
    expected["lock"] = rows["demo"]["lock"]
    expected["after"]["players"][0]["experience"] = start["experience"]
    for row in expected["after"]["items"]:
        if row[0]==3175:
            row[1] += 1
    require(rows["demo"]==expected,"expected only 3175 x2 and zero experience on private branch")


def play(a):
    android = a.mode=="android"
    require(digest(a.slot)==SOURCE, "only the known private M01 fixture is allowed")
    receipt = read(a.profiles/"receipt.json")
    require(receipt["seal"]==digest(a.seal/"seal.json"),"different freeze")
    fresh(a.out)
    rows = {}
    for label,key in (("stock","stock"),("demo","demo"),("restore","stock")):
        profile = a.profiles/key
        check_profile(profile,key=="demo")
        require(digest(profile/"profile.lock")==receipt["locks"][key],"different profile")
        out = a.out/label
        common = ["--combat-seed","1","--slot",a.slot,"--data",a.data,"--seal",a.seal,"--trace-only"]
        if android:
            pc = inspect(a.pc/label,profile,False)
            command = [MODS/"ports/android_game/replay.py",*common,"--route","--restart-lab",
                       "--adb",a.adb,"--serial",a.serial,"--avd",a.avd,"--instrument-apk",a.instrument_apk,
                       "--ui",a.ui,"--duration","280","--fixture",profile,"--output",out]
        else:
            command = [MODS/"ports/p10/replay.py",*common,"--exe",a.seal/"windows/pal4-windows-vulkan.exe",
                       "--profile",profile,"--out",out,"--frames","0","--normal-clock"]
        try:
            subprocess.run([sys.executable,"-B",*command],check=True)
        finally:
            require(digest(a.slot)==SOURCE,"private source changed")
        rows[label] = inspect(out,profile,android)
        if android:
            require(rows[label]==pc,"platform mismatch: "+label)
    verify(rows)
    save(a.out/"award.json",rows)
    print("PASS",a.mode,a.out/"award.json")


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    subs = parser.add_subparsers(dest="mode",required=True)
    for name in ("prepare","pc","android"):
        sub = subs.add_parser(name)
        keys = ["seal","profiles"]+(["official"] if name=="prepare" else ["out","slot","data"])
        if name=="android":
            keys += ["ui","pc","adb","instrument-apk"]
            sub.add_argument("--serial",required=True)
            sub.add_argument("--avd",required=True)
            sub.add_argument("--restart-lab",action="store_true",required=True)
        for key in keys:
            sub.add_argument("--"+key,type=Path,required=True)
    args = parser.parse_args()
    (prepare if args.mode=="prepare" else play)(args)
