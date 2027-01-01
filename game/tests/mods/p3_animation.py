"""Build a portable, signed UV animation fixture; no game assets or native MOD code."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

TOOLS = Path(__file__).resolve().parents[3] / "tools/mods"
API = "pal4.rules.animation"
MOD = "test.animation"
TS = """
function init():number { return 0; }
function uvBind(x:{asset:number;instance:number;material:number;slot:number;clip:number;count:number}):{clip:number} {
    if(!x.instance || !x.asset || x.count!==2 || x.slot!==0) throw new Error("wrong binding");
    return {clip:[1,-1,99,x.clip][x.material]};
}
function uvPlay(x:{asset:number;instance:number;material:number;mask:number}):{speed:number;phase:number;dynamic:number} {
    if(x.mask!==1)throw new Error("wrong active slots");
    return {speed:x.material===2?-1:2,phase:x.material===0 ? 0.25 : 0,dynamic:1};
}
function uvAdvance(x:{asset:number;instance:number;material:number;mask:number;time:number;duration:number;elapsed:number;speed:number}):{elapsed:number} {
    if(x.material===3)return {elapsed:1000000000};
    if(x.duration!==100 || x.time!==25 || x.speed!==2)throw new Error("wrong live clock");
    return {elapsed:x.elapsed*x.speed+5};
}
"""


def write(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False), encoding="utf8")


def build(host, original, output):
    def cli(*args):
        proc = subprocess.run([host, *args], capture_output=True, timeout=60)
        reply = json.loads(proc.stdout)
        if proc.returncode or not reply["ok"]:
            raise RuntimeError(reply)
        return reply["data"]

    output.mkdir(parents=True, exist_ok=False)
    trust = {"pal4.base": json.loads((original / "trust.json").read_bytes())["pal4.base"]}
    for alternate, folder in ((False, "official"), (True, "override")):
        root = output / folder
        library = root / "library"
        library.mkdir(parents=True)
        shutil.copyfile(original / "library/pal4.base.p4mod", library / "pal4.base.p4mod")
        write(root / "trust.json", trust)
        offer = cli("catalog", library, root / "trust.json")["pal4.base"]["provides"][API]
        profile = dict(base="pal4.base", enabled=[])
        if alternate:
            with tempfile.TemporaryDirectory() as work:
                project = Path(work) / "extension"
                (project / "src").mkdir(parents=True)
                key = Path(work) / "author.pem"
                trust[MOD] = subprocess.check_output(["node", TOOLS / "sign.cjs", "keygen", key]).decode().strip()
                write(project / "mod.json", dict(format=1, id=MOD, version="1.0.0", hostApi="^1.0.0",
                      role="extension", entry="src/main.ts", provides={API: offer}))
                (project / "src/main.ts").write_text(TS, encoding="utf8")
                subprocess.run([sys.executable, "-B", TOOLS / "build.py", project, library / (MOD + ".p4mod"),
                                "--host", host, "--key", key], check=True, timeout=60)
                write(root / "trust.json", trust)
            profile.update(enabled=[MOD], providers={API: MOD})
        write(root / "profile.json", profile)
        plan = cli("plan", library, root / "trust.json", root / "profile.json")
        write(root / "lock.json", plan["lock"])
        if plan["lock"]["providers"][API] != [MOD if alternate else "pal4.base"]:
            raise RuntimeError("wrong UV provider")
    print("Signed animation profiles ready:", output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for label in ("host", "official", "output"):
        parser.add_argument(label, type=Path)
    args = parser.parse_args()
    build(args.host.resolve(), args.official.resolve(), args.output.resolve())
