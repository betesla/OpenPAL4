"""Repeat the exact mixed port session on a named private Android AVD, no APK installation."""
import argparse
import json
from pathlib import Path
import re
import subprocess

from combine import read, require, verify_transcript, atomic


def run(a):
    def adb(*cmd):
        return subprocess.check_output([a.adb,"-s",a.serial,*cmd],timeout=360)

    require(re.fullmatch("emulator-[0-9]+",a.serial) and
            adb("emu","avd","name").splitlines()[0].decode()==a.avd,"private AVD required")
    require(adb("shell","getprop","sys.boot_completed").strip()==b"1","device not ready")
    report=read(a.mix/"report.json")
    commands=a.mix/"commands.jsonl"
    cases=report["cases"]
    a.output.mkdir(parents=True)
    remote=adb("shell","mktemp -d /data/local/tmp/pal4ports-XXXXXXXX").decode().strip()
    require(re.fullmatch("/data/local/tmp/pal4ports-[a-zA-Z0-9]{8}",remote),"unexpected scratch path")

    def push(path,name):
        adb("push",path,remote+"/"+name)

    def shell(cmd):
        return adb("shell","cd "+remote+" && export LD_LIBRARY_PATH=. && "+cmd).replace(b"\r\n",b"\n")

    try:
        for item in ("pal4_mod","libpal4_combat_host.so"):
            push(a.native/item,item)
        push(a.libcxx,"libc++_shared.so")
        shell("chmod 700 pal4_mod")
        push(commands,"commands")
        # Allowlist only signed libraries, public keys and JSON profiles. Never push private keys or saves.
        push(a.mix/"input/trust.json","trust.json")
        shell("mkdir library")
        for package in (a.mix/"input/library").glob("*.p4mod"):
            require(re.fullmatch(r"[a-z0-9._-]+\.p4mod",package.name) and not package.is_symlink(),package.name)
            push(package,"library/"+package.name)
        result=shell("./pal4_mod session library trust.json < commands")
        checks=verify_transcript(commands.read_bytes(),result,cases)
        require(checks==report["checks"],"Android session differs")
        print("PASS Android session",len(checks),flush=True)
        plans={}
        for tag,case in cases.items():
            root=Path(case["root"])
            push(root/"profile.json","profile.json")
            plan=json.loads(shell("./pal4_mod plan library trust.json profile.json"))["data"]
            require(plan==read(root/"plan.json"),tag,"different complete native plan")
            plans[tag]=plan["lockSha256"]
            print("PASS",tag,plans[tag],flush=True)
        proof=dict(abi=shell("getprop ro.product.cpu.abi").decode().strip(),
            api=shell("getprop ro.build.version.sdk").decode().strip(),plans=plans,checks=checks)
        if a.csb:
            push(a.native/"pal4_mod_story_patch_tests","story_check")
            shell("chmod 700 story_check")
            for name,path in zip(("M19","M01","Q01"),a.csb,strict=True):
                push(path,name+".csb")
            examples=Path(__file__).resolve().parents[1]/"story/patches"
            for name,doc in (("classic.xuliang","patch"),("demo.pacing","patch"),("demo.duel.action","action")):
                rel=name+"/content/"+doc+".json"
                shell("mkdir -p tests/"+name+"/content")
                push(examples/rel,"tests/"+rel)
            replay=shell("./story_check M19.csb M01.csb Q01.csb tests").decode().strip()
            require("PASS (real CSB VM" in replay,"Android story actions",replay)
            proof["story"]=replay
            print(replay,flush=True)
        if a.launcher:
            push(a.launcher/"libpal4_launcher.so","libpal4_launcher.so")
            push(a.launcher/"classes.dex","classes.dex")
            root=Path(cases[a.work_case]["root"])
            push(root/"lock.json","lock.json")
            push(root/"profile.json","profile.json")
            shell("mkdir mods && mv library trust.json lock.json profile.json mods/ && chmod 444 classes.dex")
            output=shell('export LD_LIBRARY_PATH="$PWD" CLASSPATH="$PWD/classes.dex" && '
                         'app_process /system/bin org.pal4.port.WorkPlanContract "$PWD/mods"').decode().strip()
            require("PASS launcher JNI work families=" in output,"Android launcher",output)
            proof["launcher"]=output
            print(output,flush=True)
        atomic(a.output/"device.json",proof)
    finally:
        adb("shell","rm -r -- "+remote)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("adb","mix","native","libcxx","output"):
        p.add_argument("--"+key,type=Path,required=True)
    for key in ("serial","avd"):
        p.add_argument("--"+key,required=True)
    p.add_argument("--launcher",type=Path,help="Directory with private JNI and WorkPlanContract dex")
    p.add_argument("--work-case",default="work")
    p.add_argument("--csb",type=Path,nargs=3,metavar=("M19","M01","Q01"),
                   help="Replay local CSB inputs on the private AVD; not included in packages")
    run(p.parse_args())
