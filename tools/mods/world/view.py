"""Exercise the same VK binary without a pal4.base library or game data."""
from pathlib import Path
import argparse
import json
import os
import shutil
import subprocess
import sys
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/"combat"))
from live import displays

def verify(exe,root,out):
    out.mkdir(parents=True,exist_ok=False)
    world=out/"world"
    world.mkdir()
    for name in ("profile.lock","profile.json","trust.json"):
        shutil.copyfile(root/name,world/name)
    shutil.copytree(root/"library",world/"library")
    assert not (world/"library/pal4.base.p4mod").exists()
    def play(label,commands):
        folder=out/label
        folder.mkdir()
        actions=[dict(op="move",direction=key) if key in ("east","west","north","south") else dict(op=key)
                 for key in commands.split()]
        (folder/"commands.json").write_text(json.dumps(actions),encoding="utf-8")
        env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_","VK_","SDL_"))}
        env.update(PAL4_TEST_DISPLAY="1",__COMPAT_LAYER="HIGHDPIAWARE")
        (folder/"monitors.json").write_text(json.dumps(displays()),encoding="utf-8")
        result=subprocess.run([exe,"--world",world,"--world-test",folder/"commands.json"],env=env,
                              cwd=folder,timeout=100,capture_output=True)
        (folder/"log.jsonl").write_bytes(result.stdout)
        (folder/"stderr.log").write_bytes(result.stderr)
        if result.returncode:raise RuntimeError(result.returncode,result.stderr[-300:])
        rows=[json.loads(row) for row in result.stdout.splitlines() if row.startswith(b"{")]
        assert len(rows)==1+len(actions) and all(row["world"]=="lantern.isle" for row in rows)
        assert len(list((folder/"frames").glob("*.bmp")))==len(rows)
        return rows
    start=play("first","east east interact west west south south east east east attack save")
    end=play("second","load attack attack east east east interact")
    assert start[-1]["view"]["mode"]=="battle" and start[-1]["view"]==end[1]["view"]
    assert end[-1]["view"]["mode"]=="won" and end[-1]["view"]["hp"]==6
    assert start[-1]["lock"]==end[-1]["lock"]
    print(json.dumps(dict(frames=len(start)+len(end),checkpoint=start[-1]["view"],final=end[-1]),ensure_ascii=False))

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("exe","root","output"):
        parser.add_argument("--"+name,type=Path,required=True)
    a=parser.parse_args()
    verify(a.exe.resolve(),a.root.resolve(),a.output.resolve())
