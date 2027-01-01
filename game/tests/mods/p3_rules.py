"""Sign once. Exercise P2 observer compatibility and P3 service/frame replacement."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

TOOLS = Path(__file__).resolve().parents[3] / "tools/mods"
KEY = "02ef6074c41bc488"  # ScriptVector3Operations::Subtract
API = "pal4.rules.damage"
SOURCE = """
function init():number { return 0; }
function oldAfter(t:number):number {
    modFrame(t,{op:"result"});
    return t;
}
function selectLoan(t:number):number {
    modFrame(t,{op:"return",value:{fromArg:1}});
    return t;
}
function overrideMagic(pair:{main:number;secondary:number}):{main:number;secondary:number}{
    return {main:-77,secondary:pair.secondary};
}
"""


def encoded(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"))


def frame(path):
    return next(f["frame"] for f in json.loads(path.read_bytes())["functions"] if f["id"]==KEY)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("host","official","before","after","out"):
        p.add_argument(key,type=Path)
    a=p.parse_args()
    old,new=frame(a.before),frame(a.after)
    if old["replace"] or new["borrowFrom"] != [1] or old["fingerprint"] not in new["compatibleFingerprints"]:
        raise ValueError("Expected an authenticated extension of the observer contract")
    a.out.mkdir(parents=True,exist_ok=False)
    with TemporaryDirectory(dir=a.out) as tmp:
        folder=Path(tmp)
        private=folder/"test.pem"
        public=subprocess.check_output(["node",TOOLS/"sign.cjs","keygen",private],text=True).strip()
        def sign(name,hooks):
            project=folder/name
            (project/"src").mkdir(parents=True)
            (project/"src/main.ts").write_text(SOURCE,encoding="utf8")
            manifest=dict(id=name,version="1.0.0",format=1,role="extension",hostApi="^1.0.0",
                          entry="src/main.ts",requires=dict(interfaces={API:"^1.0.0"}),hooks=hooks)
            (project/"mod.json").write_text(encoded(manifest),encoding="utf8")
            out=folder/(name+".p4mod")
            subprocess.run([sys.executable,"-B",TOOLS/"build.py",project,out,"--key",private,
                            "--host",a.host],check=True,stdout=subprocess.DEVNULL)
        def binding(f,phase,handler):
            return dict(target=f["target"],phase=phase,handler=handler,fingerprint=f["fingerprint"])
        sign("test.observer",[binding(old,"after","oldAfter")])
        sign("test.illegal",[binding(old,"replace","selectLoan")])
        meta=json.loads((TOOLS/"combat/pal4.base/mod.json").read_bytes())
        spec=meta["provides"][API]["structured"]["magicDamage"]
        target="@service/"+API+"::magicDamage(json)->json"
        digest=hashlib.sha256(("pal4.service.json.v1:"+target+":"+encoded(
            [spec["input"],spec["output"]])).encode()).hexdigest()
        sign("test.change",[binding(new,"replace","selectLoan"),
            dict(target=target,phase="after",handler="overrideMagic",fingerprint=digest)])
        for mode,enabled in [("observer",["test.observer"]),("change",["test.change","test.observer"]),
                             ("illegal",["test.illegal"])]:
            root=a.out/mode
            library=root/"library"
            library.mkdir(parents=True)
            trust=json.loads((a.official/"trust.json").read_bytes())
            shutil.copyfile(a.official/"library/pal4.base.p4mod",library/"pal4.base.p4mod")
            for name in enabled:
                trust[name]=public
                shutil.copyfile(folder/(name+".p4mod"),library/(name+".p4mod"))
            (root/"trust.json").write_text(encoded({k:trust[k] for k in ["pal4.base",*enabled]}))
            (root/"profile.json").write_text(encoded(dict(base="pal4.base",enabled=enabled)))
            run=subprocess.run([a.host,"plan",library,root/"trust.json",root/"profile.json"],
                               capture_output=True,timeout=30)
            result=json.loads(run.stdout)
            if mode=="illegal":
                if run.returncode==0 or result["error"]["code"]!="hook.fingerprint":
                    raise ValueError(result)
            else:
                expected=old if mode=="observer" else new
                if result["data"]["lock"]["hookFingerprints"][old["target"]]!=expected["fingerprint"]:
                    raise ValueError("incorrect negotiated ABI")
                (root/"expected.json").write_bytes(run.stdout)
            print("PASS",mode)


if __name__=="__main__":
    main()
