"""Create portable signed adventure packs and independent device configurations."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent


def run(args):
    p = subprocess.run(list(map(str,args)), capture_output=True)
    if p.returncode:
        raise RuntimeError((p.stderr or p.stdout).decode("utf-8","replace"))
    return json.loads(p.stdout)["data"]


def prepare(args):
    projects = [TOOLS/"combat/pal4.base",HERE/"demo.trial",HERE/"demo.blade",HERE/"demo.wardrobe"]
    profiles = {"pc":["demo.wardrobe","demo.trial","demo.blade"], "mobile":["demo.wardrobe"],
                "base":[], "return":["demo.blade","demo.wardrobe"]}
    materialize(args,projects,{name:dict(base="pal4.base",enabled=ids) for name,ids in profiles.items()})


def materialize(args,projects,profiles):
    output = args.output.resolve()
    output.mkdir(parents=True,exist_ok=False)
    catalog = output / "artifacts"
    catalog.mkdir()
    trust = {}
    for source in projects:
        name=json.loads((source/"mod.json").read_bytes())["id"]
        if name in trust or Path(name).name!=name or name in {"",".",".."}:
            raise ValueError("invalid project identity")
        report = run([sys.executable,"-B",TOOLS/"build.py",source,catalog/(name+".p4mod"),
                      "--host",args.host,"--key",args.key,"--clang",args.clang,"--sdk",output/"sdk"/name])
        trust[report["id"]] = report["publicKey"]
    for name, profile in profiles.items():
        root = output / name
        library = root / "library"
        library.mkdir(parents=True)
        names = [profile["base"],*profile["enabled"]]
        for pack in names:
            shutil.copyfile(catalog/(pack+".p4mod"),library/(pack+".p4mod"))
        (root/"trust.json").write_text(json.dumps({k:trust[k] for k in names}), encoding="utf-8")
        (root/"profile.json").write_text(json.dumps(profile), encoding="utf-8")
        plan = run([args.host,"plan",library,root/"trust.json",root/"profile.json"])
        (root/"plan.json").write_text(json.dumps(plan,indent=2), encoding="utf-8")
        (root/"profile.lock").write_text(json.dumps(plan["lock"],sort_keys=True,separators=(",",":")),encoding="utf-8")
        print(name,plan["lockSha256"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("host","key","clang","output"):
        parser.add_argument("--"+option, type=Path, required=True)
    prepare(parser.parse_args())
