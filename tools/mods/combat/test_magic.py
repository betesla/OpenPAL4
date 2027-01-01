"""Public formula vectors (Node 24), or signed provider/hook and save-branch checks."""
import argparse
import itertools
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

API = "pal4.rules.magic"
METHOD = "magicQuote"
BASE = Path(__file__).resolve().parent/"pal4.base"
ALTERNATE = """function alternate(x:any) {
    const cost=Math.trunc(x.cost/2);
    const access=x.repeat!==0 || (x.learned!==0 && x.forbidden===0);
    return {allowed:access && x.mp>=cost ? 1 : 0,mpDelta: -cost};
}"""


def vectors(modified):
    for i,(known,blocked,repeat,cost) in enumerate(itertools.product(
            (0,1),(0,1),(0,1),(0,1,15,64,2147483647))):
        price=cost//2 if modified else cost
        for mp in sorted({-1,0,price-1,price,2147483647}):
            args=dict(role=1001+i%4,magic=5000+i,element=i%5,
                      learned=known,forbidden=blocked,repeat=repeat,mp=mp,cost=cost)
            permitted=bool(repeat) or (known and not blocked)
            yield METHOD,args,dict(allowed=int(permitted and mp>=price),mpDelta=-price)


def offline():
    cfg=json.loads((BASE/"mod.json").read_bytes())
    methods=cfg["provides"][API]["structured"]
    if set(methods)!={METHOD} or "src/magic.ts" not in cfg["scriptParts"] or cfg["version"]!="1.9.0":
        raise ValueError("unregistered Magic source")
    source=(BASE/"src/magic.ts").read_text(encoding="utf8")+"\n"+ALTERNATE
    calls=[]
    expected=[]
    for modified in (False,True):
        for method,args,value in vectors(modified):
            if set(args)!=set(methods[method]["input"]) or set(value)!=set(methods[method]["output"]):
                raise ValueError(("schema mismatch",method))
            calls.append(("alternate" if modified else method)+"("+json.dumps(args)+")")
            expected.append(value)
    source+="\nconsole.log(JSON.stringify(["+",".join(calls)+"]))"
    result=json.loads(subprocess.check_output(["node","--input-type=commonjs-typescript"],
                                             input=source.encode(),timeout=30))
    for call,want,got in zip(calls,expected,result,strict=True):
        if got!=want:
            raise ValueError((call,want,got))
    print("PASS:",len(calls),"Magic TS vectors (not host execution)")


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("host",type=Path,nargs="?")
    p.add_argument("official",type=Path,nargs="?")
    p.add_argument("--profiles",type=Path)
    p.add_argument("--offline",action="store_true")
    a=p.parse_args()
    if a.offline:
        if a.host or a.official or a.profiles:
            p.error("--offline cannot run a host")
        return offline()
    if not a.host or not a.official:
        p.error("specify host and official or --offline")
    from signed_rule_case import exercise
    with TemporaryDirectory() as tmp:
        exercise(a.host.resolve(),a.official.resolve(),Path(tmp),a.profiles,
                 api=API,extension="test.magic",method=METHOD,vectors=vectors,
                 alternate=ALTERNATE,provider_source=ALTERNATE.replace("function alternate(","function magicQuote("))


if __name__=="__main__":
    main()
