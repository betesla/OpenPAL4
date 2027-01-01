"""Make a local signed display policy; observe both the GPU and the panel's real hit test."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
from unittest.mock import patch

MODS = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(MODS / "dev"))
from player import Player, atomic, require
from visual import observe


def run(*args):
    return subprocess.check_output([str(x) for x in args])


def write(root, base, host, samples):
    lib=root/"library"
    lib.mkdir(parents=True)
    key=root/"test.pem"
    run("node",MODS/"sign.cjs","keygen",key)
    src=root/"source"
    (src/"content").mkdir(parents=True)
    owner="test.layout"
    (src/"src").mkdir()
    (src/"src/main.ts").write_text("function init():number{return 0;}\nfunction status(n:number):number{return n;}\n",encoding="ascii")
    atomic(src/"mod.json",dict(format=1,id=owner,version="1.0.0",role="extension",hostApi="^1.0.0",
           entry="src/main.ts",provides={"ui.actions":dict(version="1.0.0",multi=True,methods=["status"])},
           resources={"render/display":"content/display.json","ui/panels/test":"content/panel.json"}))
    atomic(src/"content/display.json",dict(format=1,samples=samples,video="fill_width_crop"))
    atomic(src/"content/panel.json",dict(format=1,id="test",safeInset=28,controls=[
           dict(type="button",id="report",text="Display",action="status",anchor="br",x=10,y=20,width=100,height=40)]))
    shutil.copyfile(base/"library/pal4.base.p4mod",lib/"pal4.base.p4mod")
    pkg=json.loads(run(sys.executable,"-B",MODS/"build.py",src,lib/(owner+".p4mod"),"--key",key,"--host",host))
    atomic(root/"trust.json",{"pal4.base":json.loads((base/"trust.json").read_bytes())["pal4.base"],
           owner:pkg["data"]["publicKey"]})
    atomic(root/"profile.json",dict(base="pal4.base",enabled=[owner]))
    out=json.loads(run(host,"apply",lib,root/"trust.json",root/"profile.json",root/"profile.lock"))
    require(out["ok"],"apply",str(out))
    atomic(root/"apply.json",out["data"])


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("base","root","host","out","exe","data","slot"):
        p.add_argument("--"+name,type=lambda x:Path(x).resolve(),required=True)
    p.add_argument("--samples",type=int,default=8,choices=(1,2,4,8))
    p.add_argument("--fallback-icd",type=lambda path:Path(path).resolve(),
                   help="local software Vulkan driver for actual unsupported-sample tests")
    a=p.parse_args()
    if not a.root.exists():
        write(a.root,a.base,a.host,a.samples)
    a.out.mkdir(parents=True)
    status=json.loads((a.root/"apply.json").read_bytes())
    player=Player(a.out,a.exe,a.data,a.slot,inspection=True)
    try:
        popen=subprocess.Popen
        def launch(*args,**kw):
            if a.fallback_icd and "PAL4_MOD_ROOT" in (kw.get("env") or {}):
                kw["env"].update(VK_DRIVER_FILES=str(a.fallback_icd),VK_ICD_FILENAMES=str(a.fallback_icd),
                                 LP_NUM_THREADS="3")
            return popen(*args,**kw)
        with patch.object(subprocess,"Popen",launch):
            state=player.start(dict(root=str(a.root),digest=status["lockSha256"]))
        require(state["lockSha256"]==status["lockSha256"],"lock","unexpected plan")
        frame=observe(player,a.out,True,{"when":{"ready":True,"camera":True,"state":1,"hud":True,"waiting":False},"timeoutMs":60000})
        v=frame["visual"]
        r=v["display"]
        print(r,v["controls"],flush=True)
        require(r["crop"] and r["requested"]==a.samples and r["active"] in (1,2,4,8)
                and r["active"]<=a.samples and r["mask"]&r["active"]
                and (r["reason"]=="none")== (a.samples==r["active"]),"samples",str(r))
        if a.fallback_icd:
            require(r["reason"]=="unsupported" and not r["mask"] & a.samples and r["active"]<a.samples,
                    "fallback",str(r))
        require(any(c["id"]=="report" and c["rect"]==[662,512,100,40] and c["hit"] for c in v["controls"]),
                "layout","missing aligned control")
        player.verify_inputs()
        atomic(a.out/"evidence.json",dict(samples=r,controls=v["controls"],display=player.check_display()))
    finally:
        player.close()


if __name__=="__main__":
    main()
