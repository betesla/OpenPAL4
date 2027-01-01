"""Run the same signed decisions on a desktop and an explicitly chosen local AVD."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile

import p3_services as services


def run(args):
    def adb(*items):
        return subprocess.check_output([args.adb, "-s", args.serial, *items], timeout=180)

    if not re.fullmatch("emulator-[0-9]+", args.serial) or adb("emu","avd","name").splitlines()[0].decode()!=args.avd:
        raise RuntimeError("Use the designated private AVD")
    if adb("shell","getprop","sys.boot_completed").strip()!=b"1":
        raise RuntimeError("Android has not finished booting")
    root = adb("shell","mktemp -d /data/local/tmp/pal4-p3-XXXXXXXX").decode().strip()
    if not re.fullmatch("/data/local/tmp/pal4-p3-[a-zA-Z0-9]{8}", root):
        raise RuntimeError("Invalid Android scratch path")

    def push(local, name):
        adb("push", local, root+"/"+name)

    def shell(cmd):
        return adb("shell", "cd "+root+" && export LD_LIBRARY_PATH=. && "+cmd).replace(b"\r\n",b"\n")

    def save(name, output):
        (args.out/name).write_bytes(output)

    def compare(name, actual, reference):
        save(name+".android",actual)
        save(name+".pc",reference)
        if actual.strip()!=reference.replace(b"\r\n",b"\n").strip():
            raise RuntimeError("Different results: "+name)
        print("PASS",name,hashlib.sha256(actual.strip()).hexdigest(),flush=True)

    try:
        args.out.mkdir(exist_ok=False,parents=True)
        for name in ("pal4_mod","pal4_mod_p0_probe","libpal4_combat_host.so"):
            push(args.native/name,name)
        push(args.libcxx,"libc++_shared.so")
        shell("chmod 700 pal4_mod pal4_mod_p0_probe")
        for name,folder in (("official",args.official),("observer",args.rules/"observer"),("change",args.rules/"change")):
            shell("mkdir "+name)
            for path in ("library","trust.json","profile.json"):
                push(folder/path,name+"/"+path)
            local=[folder/path for path in ("library","trust.json","profile.json")]
            pc=subprocess.check_output([args.host,"plan",*local])
            android=shell(f"./pal4_mod plan {name}/library {name}/trust.json {name}/profile.json")
            compare(name+".plan",android,pc)
            with tempfile.TemporaryDirectory() as temp:
                lock=Path(temp)/"lock.json"
                lock.write_text(json.dumps(json.loads(pc)["data"]["lock"]),encoding="utf8")
                push(lock,name+"/lock.json")
            pc=subprocess.check_output([args.host.with_name("pal4_mod_p0_probe.exe"),"--rules",folder])
            android=shell("./pal4_mod_p0_probe --rules "+root+"/"+name)
            compare(name+".rules",android,pc)
        with tempfile.TemporaryDirectory() as directory:
            tmp=Path(directory)
            library,trust=services.sign(args.host,args.clang,args.official,tmp)
            services.exercise(args.host,library,trust)
            # Never push the temporary project's signing key.
            push(library,"services")
            push(trust,"trust.json")
            commands=tmp/"commands"
            commands.write_bytes(b"".join(json.dumps(cmd).encode()+b"\n" for cmd,_ in services.scenarios()))
            push(commands,"commands")
            replies=shell("./pal4_mod session services trust.json < commands")
            save("services.jsonl",replies)
            services.verify(replies)
        push(args.uvprofiles,"uv")
        for source, target in (("mods/libpal4_combat_host.so","uv/libpal4_combat_host.so"),
                               ("mods/pal4_mod_p3_animation","uv/animation"),
                               ("pal4-uv-animation-tests","uv/legacy")):
            push(args.uvnative/source,target)
        pc=subprocess.check_output([args.uvpc/"mods/pal4_mod_p3_animation.exe",args.uvprofiles])
        android=shell("cd uv && export LD_LIBRARY_PATH=.:.. && chmod 700 animation legacy && ./animation .")
        compare("animation",android,pc)
        print(shell("cd uv && export LD_LIBRARY_PATH=.:.. && ./legacy").decode())
    finally:
        adb("shell","rm -r -- "+root)


if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("avd","serial"):
        p.add_argument("--"+key, required=True)
    for key in ("adb","libcxx","host","clang","native","uvnative","uvpc","official","rules","uvprofiles","out"):
        p.add_argument("--"+key,required=True,type=Path)
    run(p.parse_args())
