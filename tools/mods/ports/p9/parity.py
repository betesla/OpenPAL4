"""Same signed profiles on a sealed Windows host and an isolated Android AVD."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess


def run(*args, data=None, check=True):
    p = subprocess.run(list(map(str, args)), input=data, capture_output=True, timeout=180)
    if check and p.returncode:
        raise RuntimeError((p.stderr or p.stdout)[:640])
    return p.stdout.replace(b"\r\n", b"\n")


def compare(a, *, suites=(), profiles=None, extra=None):
    def adb(*cmd, **kwargs):
        return run(a.adb, "-s", a.serial, *cmd, **kwargs)
    if not re.fullmatch("emulator-[0-9]+", a.serial) or adb("emu", "avd", "name").splitlines()[0].decode()!=a.avd:
        raise ValueError("expected isolated emulator")
    frozen=a.root/"frozen"
    files=json.loads((frozen/"seal.json").read_bytes())["files"]
    host=frozen/"windows/pal4_mod.exe"
    for f in (host, frozen/"android/pal4_mod"):
        assert hashlib.sha256(f.read_bytes()).hexdigest()==files[f.relative_to(frozen).as_posix()]["sha256"]
    tmp=adb("shell","mktemp -d /data/local/tmp/p9-XXXXXXXX").decode().strip()
    if not re.fullmatch("/data/local/tmp/p9-[A-Za-z0-9]{8}",tmp):
        raise RuntimeError(tmp)
    def shell(cmd, **kwargs):
        return adb("shell","cd "+tmp+" && export LD_LIBRARY_PATH="+tmp+" && "+cmd,**kwargs)
    def push(f,dest):
        adb("push",f,tmp+"/"+dest)
    results={}
    try:
        push(frozen/"android/pal4_mod","pal4_mod")
        push(a.libcxx,"libc++_shared.so")
        shell("chmod 700 pal4_mod")
        for suite in ("view_layers","battle_framework","party","wardrobe","presentation_pack","p5","story_dialogue")+tuple(suites):
            name="pal4_mod_"+suite+"_tests"
            push(a.native/name,name)
            out=shell("chmod 700 "+name+" && ./"+name).decode()
            print(suite,out[-120:],flush=True)
            results[suite]=out
        if a.runs:
            push(a.root/"touch","touch")
            shell("chmod 700 touch")
            for case in ("five","six"):
                manifest=json.loads((a.runs/case/"receipt.json").read_bytes())
                assert manifest["exe"]==files["windows/pal4-windows-vulkan.exe"]["sha256"]
                rows=[json.loads(r) for r in (a.runs/case/"logs/combat-inputs.jsonl").read_bytes().splitlines()]
                last=manifest["native"][-1]
                actor=next(item["actor"] for r in rows for item in r.get("actors",[]) if item["record_id"]==last)
                points=set()
                for i,r in enumerate(rows):
                    if r.get("event")=="combat_camera_before_attack_pointer" and r["control_actor"]==actor:
                        assert rows[i-1]["event"]=="attack_pointer"
                        points.add(tuple(r["viewport"]+rows[i-1]["window"]))
                assert points and manifest["turns"][str(last)]>0
                for pt in points:
                    out=shell("./touch "+" ".join(map(str,map(int,pt))))
                    assert b"PASS pointer" in out
                    print(case,actor,pt,out,flush=True)
                results["touch/"+case]=dict(instance=last,actor=actor,points=sorted(points))
        caps=json.loads(shell("./pal4_mod capabilities"))
        assert caps==json.loads(run(host,"capabilities"))
        paths=["roster/"+name for name in
               "classic three four five six growth full heal manual logic cancel reject duo quick swap defeat legacyA legacyB extra nativeDemo badid badfive unknown duplicate limitOnly oversize".split()]
        paths+=["leader","control3/manual","control3/exercise","media","sdk/test92"]
        if profiles is not None:paths=list(profiles)
        if a.profile:
            assert all(path in paths for path in a.profile)
            paths=a.profile
        for i,path in enumerate(paths):
            d=a.root/path
            remote="p"+str(i)
            shell("mkdir "+remote)
            def sh(line,**kwargs):
                return shell("cd "+remote+" && "+line,**kwargs)
            for name in ("library","profile.json","trust.json"):
                push(d/name,remote+"/"+name)
            bad=(d/"previous.json").is_file()
            if bad:
                push(d/"previous.json",remote+"/previous.json")
                assert json.loads(sh("../pal4_mod apply library trust.json previous.json previous.lock"))["ok"]
                sh("cp previous.lock chosen.lock")
            mobile=json.loads(sh("../pal4_mod apply library trust.json profile.json chosen.lock",check=not bad))
            if bad:
                pc=json.loads((d/"result.json").read_bytes())
                assert not mobile["ok"] and mobile["error"]==pc["error"] and mobile["error"]["code"] in ("formation.invalid","database.invalid","database.conflict")
                sh("cmp previous.lock chosen.lock")
                results[path]=mobile["error"]
                continue
            pc=json.loads(run(host,"plan",d/"library",d/"trust.json",d/"profile.json"))["data"]
            assert mobile["ok"] and pc["lock"]==mobile["data"]["lock"],path
            profile=json.loads((d/"profile.json").read_bytes())
            requests=[dict(op="activate",request="parity",profile=profile,lock=pc["lock"])]
            if "demo.sundial" in profile["enabled"]:
                for handler,n in (("initiative",25),("impact",15),("choose",1089),("settle",1)):
                    requests.append(dict(op="service.call",api="battle.framework",owner="demo.sundial",handler=handler,value=n))
            expected=extra(profile,requests) if extra else []
            wire=b"".join(json.dumps(r).encode()+b"\n" for r in requests)
            local=run(host,"session",d/"library",d/"trust.json",data=wire)
            command=a.output.parent/(remote+".jsonl")
            command.write_bytes(wire)
            push(command,remote+"/commands")
            device=sh("../pal4_mod session library trust.json < commands")
            rows=list(map(json.loads,device.splitlines()))
            assert rows==list(map(json.loads,local.splitlines())) and len(rows)==len(requests)+1 and all(x["ok"] for x in rows),(path,rows[:2])
            results[path]=pc["lockSha256"]
            if expected:
                replies=[r["data"]["result"] for r in rows[-len(expected):]]
                assert replies==expected,(path,replies)
                results[path]={"lock":pc["lockSha256"],"responses":replies}
            print(path,results[path],flush=True)
        a.output.write_text(json.dumps(results,indent=2),encoding="utf8")
    finally:
        adb("shell","rm -r -- "+tmp)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("root","libcxx","adb","native","output"):
        p.add_argument("--"+name,required=True,type=Path)
    p.add_argument("--profile",action="append")
    p.add_argument("--runs",type=Path)
    p.add_argument("--serial",required=True)
    p.add_argument("--avd",required=True)
    compare(p.parse_args())
