"""Run actual signed rules through the headless host. No save, player or patched APK required."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

HERE=Path(__file__).resolve().parent
API="pal4.rules.probability"
EXT="test.probability"


def encoded(x):
    return json.dumps(x,sort_keys=True,separators=(",",":"))


def f(x):
    return struct.unpack("f",struct.pack("f",x))[0]


def run(host,official,tmp):
    library=tmp/"library"
    library.mkdir()
    shutil.copyfile(official/"library/pal4.base.p4mod",library/"pal4.base.p4mod")
    key=tmp/"local.pem"
    public=subprocess.check_output(["node",HERE.parent/"sign.cjs","keygen",key],text=True).strip()
    trust=tmp/"trust.json"
    trust.write_text(encoded({"pal4.base":json.loads((official/"trust.json").read_bytes())["pal4.base"],EXT:public}))
    spec=json.loads((HERE/"pal4.base/mod.json").read_bytes())["provides"][API]["structured"]["probFloat"]
    target="@service/"+API+"::probFloat(json)->json"
    digest=hashlib.sha256(("pal4.service.json.v1:"+target+":"+
                           encoded([spec["input"],spec["output"]])).encode()).hexdigest()
    project=tmp/"extension"
    (project/"src").mkdir(parents=True)
    (project/"src/main.ts").write_text("""function init():number { return 0; }
function alternate(x:{property:number}):{value:number} { return {value:x.property*0.5}; }
""",encoding="utf8")
    manifest=dict(format=1,role="extension",id=EXT,entry="src/main.ts",version="1.0.0",hostApi="^1.0.0",
                  requires=dict(interfaces={API:"^1.0.0"}),
                  hooks=[dict(target=target,phase="replace",fingerprint=digest,handler="alternate")])
    (project/"mod.json").write_text(encoded(manifest))
    subprocess.run([sys.executable,"-B",HERE.parent/"build.py",project,library/(EXT+".p4mod"),
                    "--host",host,"--key",key],check=True,timeout=60)
    cases=[]
    for index,enabled in enumerate([[],[EXT],[]]):
        cases.append((dict(op="activate",profile=dict(base="pal4.base",enabled=enabled),
                           request="probability"+str(index)),None))
        def rule(method,value,**fields):
            cases.append((dict(op="service.json",api=API,handler=method,version="^1.0.0",value=fields),value))
        rule("probHit",f(0.4)+f(f(0.1)*2)+f(0.1),attack=1,defense=4294967295,
             scale=f(0.1),base=f(0.4),bonus=f(0.1))
        rule("probHit",0,attack=0,defense=100,scale=1,base=0,bonus=0)
        rule("probDodge",f(0.3)+f(f(0.02)*5)+f(f(0.05)*2)+f(0.1),attackFirst=15,
             defenseFirst=10,attackSecond=12,defenseSecond=10,firstScale=f(0.02),
             secondScale=f(0.05),base=f(0.3),bonus=f(0.1))
        rule("probCritical",-0.25,numerator=-1,denominator=4,scale=1)
        rule("probCritical",1,numerator=4,denominator=1,scale=1)
        rule("probFloat",0.125 if enabled else 0.25+f(0.01),property=0.25)
        rule("probMultiplier",0,base=2,stat=4,scale=0.5)
        rule("probMultiplier",f(0.01),base=1,stat=4,scale=0.5)
        for group,last in enumerate([5,6,1],1):
            rule("probIndexed",0.25,group=group,index=last,threshold=0.25)
            rule("probIndexed",-1,group=group,index=4294967295,threshold=-1)
    transcript=subprocess.run([host,"session",library,trust],check=True,capture_output=True,
                              input="".join(encoded(cmd)+"\n" for cmd,_ in cases).encode(),timeout=60)
    ready,*replies=map(json.loads,transcript.stdout.splitlines())
    if ready.get("data")!={"protocol":1} or len(replies)!=len(cases):
        raise RuntimeError("unexpected session transcript")
    for (cmd,expected),reply in zip(cases,replies):
        if not reply["ok"] or (expected is not None and reply["data"]["result"]!={"value":expected}):
            raise RuntimeError((cmd,expected,reply))
    print("PASS: signed probability services, replacement and restored base")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host",type=Path)
    parser.add_argument("official",type=Path)
    options=parser.parse_args()
    with TemporaryDirectory() as folder:
        run(options.host.resolve(),options.official.resolve(),Path(folder))
