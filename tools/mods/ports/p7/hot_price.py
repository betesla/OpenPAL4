"""Change one TypeScript price in the multi-record fixture; drive an unchanged preview."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
from replay import TOOLS, play


def build(a):
    src, dest = a.profile, a.out / "candidate"
    dest.mkdir(parents=True)
    shutil.copytree(src / "project", dest / "project")
    for filename in ("profile.json", "trust.json"):
        shutil.copyfile(src / filename, dest / filename)
    lib = dest / "library"
    lib.mkdir()
    shutil.copyfile(src / "library/pal4.base.p4mod", lib / "pal4.base.p4mod")
    code = dest / "project/src/main.ts"
    original = code.read_text("utf8")
    if original.count("amount:10") != 1:
        raise ValueError("use the layer_bundle.py project")
    code.write_text(original.replace("amount:10","amount:17").replace("10 文","17 文"),"utf8")
    subprocess.run([sys.executable, "-B", TOOLS / "build.py", dest / "project", lib / "probe.bundle.p4mod",
                    "--key",a.key,"--host",a.host],check=True)
    result = json.loads(subprocess.check_output([a.host, "apply", lib, dest / "trust.json",
                                                 dest / "profile.json",dest / "profile.lock"]))
    if not result["ok"]:
        raise ValueError(result["error"])
    a.candidate = dest
    a.new_lock = result["data"]["lockSha256"]
    a.case, a.out = "checkout", a.out / "play"
    play(a)


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for k in ("exe","data","slot","profile","out","host","key"):
        parser.add_argument("--"+k,type=lambda v:Path(v).resolve(),required=True)
    build(parser.parse_args())
