"""Launch isolated, interactive Windows review copies. No build, network, release or automation."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess

CHOICES = ("base", "trial", "return", "party", "chain", "direction", "dusk", "rune", "isle", "manager",
           "without", "restored")


def path(config, key):
    value=Path(config[key])
    if not value.is_absolute():
        raise ValueError("Use an absolute local path for "+key)
    return value.resolve(strict=True)


def start(args):
    cfg=json.loads(args.config.read_bytes())
    root=args.config.resolve().parent
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_", "VK_", "SDL_"))}
    mode=args.mode
    if mode == "manager":
        exe=path(cfg,"manager")
        return subprocess.call([exe],env=env,cwd=exe.parent)
    env["PAL4_MANAGER_EXE"]=str(path(cfg,"manager"))
    exe=path(cfg,"exe")
    work=root/"sessions"/mode
    work.mkdir(exist_ok=True,parents=True)
    if mode=="isle":
        world=path(cfg,"world")
        private=work/"world"
        if not private.exists():
            # Copy the signed, executable-free world only. No game data or saves.
            temp=work/"new"
            temp.mkdir()
            for member in ("trust.json","profile.json","profile.lock"):
                shutil.copyfile(world/member,temp/member)
            shutil.copytree(world/"library",temp/"library")
            temp.rename(private)
        return subprocess.call([exe,"--world",private],env=env,cwd=work)
    profiles={"base":"classic","party":"four","chain":"chain","direction":"replace","dusk":"dusk","rune":"rune"}
    if mode in profiles:
        profile=path(cfg,"sets")/profiles[mode]
    else:
        profile=path(cfg,"chapters")/("mobile" if mode=="without" else "pc")
    env["PAL4_MOD_ROOT"]=str(profile)
    env["PAL4_MOD_LOG"]=str(work/"hits.jsonl")
    slot=path(cfg,{"trial":"funded","return":"won","without":"progress","restored":"progress"}.get(mode,"original"))
    user=work/"user"
    target=user/"save/0.dat"
    target.parent.mkdir(exist_ok=True,parents=True)
    if not target.exists():
        with target.open("xb") as output:
            output.write(slot.read_bytes())
    return subprocess.call([exe,"--play","--data",path(cfg,"data"),"--save-root",user,
                            "--logs",work/"logs","--load-slot","0"],env=env,cwd=work)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config",type=Path)
    parser.add_argument("mode",choices=CHOICES)
    raise SystemExit(start(parser.parse_args()))
