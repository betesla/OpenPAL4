"""Native-equivalent study rules; --offline runs no host, player or device."""
import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parent/"pal4.base"
API="pal4.rules.study"
ALTERNATE="""function alternate(x:any):{allowed:number} {
    return {allowed:x.remaining>=x.cost && x.invested+2>=x.minimum ? 1 : 0};
}"""


def vectors(modified):
    # Include the exact legacy conditional comparison, not a test against
    # normalized slot 2 for ROLE_ID 1003.
    for role in (0,1,2,3,1001,1002,1003,1004):
        for level in (1,2,99,150):
            yield "studyAllowance",dict(role=role,level=level),dict(value=level+(9 if role==2 else 4))
    for element in range(5):
        for minimum in (0,2,7):
            for spent in (0,1,5,7):
                for remaining in (-1,4,5,6):
                    x=dict(role=1001,level=12,magic=5000+element,element=element,cost=5,
                           minimum=minimum,paid=0,available=16,invested=spent,remaining=remaining)
                    yield "studyAdmission",x,dict(allowed=int(remaining>=5 and spent+(2 if modified else 0)>=minimum))


def offline(source):
    manifest=json.loads((ROOT/"mod.json").read_bytes())
    methods=manifest["provides"][API]["structured"]
    assert manifest["version"]=="1.9.0" and "src/study.ts" in manifest["scriptParts"]
    assert set(methods)=={op for op,_,_ in vectors(False)}
    commands=[]
    expected=[]
    for modified in (False,True):
        for op,x,want in vectors(modified):
            assert set(x)==set(methods[op]["input"]) and set(want)==set(methods[op]["output"])
            call="alternate" if modified and op=="studyAdmission" else op
            commands.append(call+"("+json.dumps(x)+")")
            expected.append(want)
    prog=source+"\n"+ALTERNATE+"\nconsole.log(JSON.stringify(["+",".join(commands)+"]))"
    got=json.loads(subprocess.check_output(["node","--input-type=commonjs-typescript"],input=prog.encode(),timeout=25))
    for call,value,want in zip(commands,got,expected,strict=True):
        if value!=want:raise ValueError((call,value,want))
    print("PASS",len(expected),"offline TypeScript decisions (not a host test)")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("host",type=Path,nargs="?")
    p.add_argument("official",type=Path,nargs="?")
    p.add_argument("--profiles",type=Path)
    p.add_argument("--offline",action="store_true")
    a=p.parse_args()
    text=(ROOT/"src/study.ts").read_text(encoding="utf8")
    if a.offline:
        if a.host or a.official or a.profiles:p.error("--offline excludes host options")
        offline(text)
    else:
        if not a.host or not a.official:p.error("specify host and official or --offline")
        from signed_rule_case import exercise
        with TemporaryDirectory() as tmp:
            exercise(a.host.resolve(),a.official.resolve(),Path(tmp),a.profiles,
                     api=API,extension="test.study",method="studyAdmission",alternate=ALTERNATE,
                     vectors=vectors,provider_source=text.replace("x.invested>=x.minimum","x.invested+2>=x.minimum"))
