"""Build test-only profiles against sealed tools, then drive the isolated frozen player."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

HERE=Path(__file__).resolve().parent
TOOLS=HERE.parents[1]
ROOT=TOOLS.parents[1]
PY=[sys.executable,"-B"]

def run(*cmd):
    print("RUN",*cmd,flush=True)
    subprocess.run(list(map(str,cmd)),check=True,cwd=ROOT)

def probe(a):
    f=a.root/"frozen"
    host=f/"windows/pal4_mod.exe"
    suite=a.root/a.suite
    out=a.lab/a.suite
    def verify():
        run(*PY,HERE.parent/"p8/freeze.py","verify","--out",f)
    def replay(group,name,tag,*extra,slot=a.slot):
        run(*PY,HERE/"replay.py","--data",a.data,"--exe",a.exe,"--seal",f,"--profile",suite/group/name,
            "--out",out/tag,"--slot",slot,*extra)
    def roster(case):
        run(*PY,HERE.parent/"p9/roster.py",suite/"roster",host,a.base,a.exe,a.data,a.slot,out/"roster",case,
            "--fast","--clang",a.clang)
    verify()
    if a.phase=="build":
        if suite.is_relative_to(ROOT) or out.is_relative_to(ROOT):raise ValueError("use private output directories")
        suite.mkdir();out.mkdir(parents=True)
        keys=[suite/(x+".pem") for x in ("local","supplier")]
        for k in keys:run("node",TOOLS/"sign.cjs","keygen",k)
        common=["--host",host,"--key",keys[0]]
        run(*PY,HERE/"database/fixture.py",*common,"--base",a.base,"--out",suite/"db")
        run(*PY,HERE/"content/probe.py","build",*common,"--supplier-key",keys[1],"--base",a.base,"--out",suite/"content")
        run(*PY,HERE/"world/fixture.py",*common,"--out",suite/"world","--respawn-ms",45000)
    elif a.phase=="fixtures":
        run(*PY,HERE/"fixtures.py","--host",host,"--key",suite/"local.pem","--seal",f,"--db",suite/"db",
            "--world",suite/"world","--battle",suite/"roster/snapshotTS","--out",suite/"rules")
    elif a.phase=="content":
        run(*PY,HERE/"content/probe.py","play","--profile",suite/"content","--exe",a.exe,"--data",a.data,
            "--slot",a.slot,"--out",out/"content","--compare")
    elif a.phase=="clones":
        replay("db","clones","clones","--require-save")
    elif a.phase in ("combined","rollback","managed","spawns"):
        opts=[] if a.phase=="rollback" else ["--require-save"]
        replay("rules",a.phase,a.phase,*opts)
    elif a.phase in ("off","flat","rate","both","cold","warm","worldOff"):
        world=a.phase in ("cold","warm","worldOff")
        name={"cold":"spawns","warm":"spawns","worldOff":"off","both":"combined"}.get(a.phase,a.phase)
        saved=out/("spawns" if world else "combined")/"private/save/31.dat"
        marker={"off":"layer base story=","flat":"rules.reward mount","spawns":"world.spawn.observe"}.get(name,"party proof=")
        replay("rules",name,a.phase,"--catalog","--inspect",marker,slot=saved)
    else:roster(a.phase)
    verify()
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("root","lab","slot","base","exe","data","clang"):
        p.add_argument("--"+k,type=lambda v:Path(v).resolve(),required=True)
    p.add_argument("--suite",choices=("release","retest"),default="release")
    p.add_argument("phase",choices=("build","classic","six","snapshotTS","snapshotWasm","snapshotBad","fixtures",
        "content","clones","combined","rollback","managed","spawns","off","flat","rate","both","cold","warm","worldOff"))
    probe(p.parse_args())
