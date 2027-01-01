"""Replay signed PC test profiles on a named private Android emulator; no APK, save or signing key."""
from pathlib import Path
import argparse
import json
import re
import shutil
import subprocess


def check(ok, what):
    if not ok:
        raise RuntimeError(what)


def invoke(*args, negative=False):
    p=subprocess.run([str(x) for x in args],stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=240)
    if (p.returncode != 0) != negative:
        raise RuntimeError((p.stderr+p.stdout)[:500].decode("utf8","replace"))
    return p.stdout.replace(b"\r\n",b"\n")


def read(path):
    return json.loads(path.read_bytes())


def mix(roots, dest):
    lib=dest/"library"
    lib.mkdir(parents=True)
    trust={}
    enabled=[]
    for src in roots:
        for name, key in read(src/"trust.json").items():
            check(trust.setdefault(name,key)==key,"trusted key mismatch")
        enabled.extend(read(src/"profile.json")["enabled"])
        for p in (src/"library").glob("*.p4mod"):
            if (lib/p.name).exists():
                check((lib/p.name).read_bytes()==p.read_bytes(),"inconsistent shared package")
            else:
                shutil.copyfile(p,lib/p.name)
    (dest/"trust.json").write_text(json.dumps(trust),"utf8")
    (dest/"profile.json").write_text(json.dumps(dict(base="pal4.base",enabled=enabled)),"utf8")
    return dest


def run(a):
    def adb(*args,negative=False):
        return invoke(a.adb,"-s",a.serial,*args,negative=negative)
    check(re.fullmatch(r"emulator-[0-9]+",a.serial) and
          adb("emu","avd","name").splitlines()[0].decode()==a.avd,"wrong AVD")
    check(adb("shell","getprop","sys.boot_completed").strip()==b"1","boot pending")
    a.output.mkdir(parents=True)
    profiles={"wine":a.trial/"wine","chain":a.trial/"chain","exclusive":a.trial/"conflict",
              "feast":a.feast,"views":a.views/"views","display":a.display,"base":a.views/"base"}
    profiles["combined"]=mix([profiles[k] for k in ("wine","feast","views","display")],a.output/"combined")
    target=adb("shell","mktemp -d /data/local/tmp/vkmods-XXXXXXXX").decode().strip()
    check(re.fullmatch("/data/local/tmp/vkmods-[a-zA-Z0-9]{8}",target),"unexpected temporary directory")
    def put(src,name):
        check(src.is_file() and not src.is_symlink(),str(src))
        adb("push",src,target+"/"+name)
    def shell(cmd,negative=False):
        return adb("shell","cd "+target+" && export LD_LIBRARY_PATH=. && "+cmd,negative=negative)
    report={}
    try:
        for f in ("pal4_mod","libpal4_combat_host.so","pal4_mod_p5_tests","pal4_mod_story_patch_tests"):
            put(a.native/f,f)
        put(a.libcxx,"libc++_shared.so")
        shell("chmod 700 pal4_mod pal4_mod_p5_tests pal4_mod_story_patch_tests")
        report["abi"]=shell("getprop ro.product.cpu.abi").decode().strip()
        report["api"]=shell("getprop ro.build.version.sdk").decode().strip()
        report["contracts"]=shell("./pal4_mod_p5_tests").decode().strip()
        check("PASS " in report["contracts"],"P5 tests")
        print(report["abi"],report["api"],report["contracts"],flush=True)
        examples=Path(__file__).resolve().parents[2]/"story/patches"
        for name,path in zip(("M19","M01","Q01"),a.csb,strict=True):
            put(path,name+".csb")
        for name,file in (("classic.xuliang","patch"),("demo.pacing","patch"),("demo.duel.action","action")):
            rel=name+"/content/"+file+".json"
            shell("mkdir -p samples/"+name+"/content")
            put(examples/rel,"samples/"+rel)
        story=shell("./pal4_mod_story_patch_tests M19.csb M01.csb Q01.csb samples")
        check(b"PASS (real CSB VM" in story,"CSB VM")
        report["story"]=story.decode()
        print(report["story"],flush=True)
        for label,folder in profiles.items():
            bad=label=="exclusive"
            desktop=json.loads(invoke(a.host,"plan",folder/"library",folder/"trust.json",folder/"profile.json",negative=bad))
            shell("mkdir -p "+label+"/library")
            for name in ("trust.json","profile.json"):
                put(folder/name,label+"/"+name)
            for file in (folder/"library").glob("*.p4mod"):
                check(re.fullmatch(r"[a-z0-9._-]+\.p4mod",file.name),file.name)
                put(file,label+"/library/"+file.name)
            mobile=json.loads(shell("./pal4_mod plan "+label+"/library "+label+"/trust.json "+label+"/profile.json",negative=bad))
            check(desktop==mobile,label+" differs across platforms")
            if bad:
                check(mobile["error"]["code"]=="story.invalid" and "exclusive" in mobile["error"]["message"],"expected conflict")
                report[label]=mobile["error"]
            else:
                report[label]=mobile["data"]["lockSha256"]
                if label=="combined":
                    invoke(a.host,"apply",folder/"library",folder/"trust.json",folder/"profile.json",folder/"profile.lock")
                    check(read(folder/"profile.lock")==mobile["data"]["lock"],"published lock mismatch")
                    for op in ("apply","replay"):
                        result=json.loads(shell("./pal4_mod "+op+" combined/library combined/trust.json combined/profile.json combined/profile.lock"))
                        check(result["data"]["lockSha256"]==report[label],op)
            print("PASS",label,report[label],flush=True)
        (a.output/"report.json").write_text(json.dumps(report,indent=2),"utf8")
    finally:
        adb("shell","rm -r -- "+target)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("adb","host","native","libcxx","output","trial","feast","views","display"):
        p.add_argument("--"+name,type=lambda x:Path(x).resolve(),required=True)
    for name in ("serial","avd"):
        p.add_argument("--"+name,required=True)
    p.add_argument("--csb",type=Path,nargs=3,required=True)
    run(p.parse_args())
