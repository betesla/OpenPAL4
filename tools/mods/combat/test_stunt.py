"""Check public stunt formulas, or exercise signed packages through a private host session."""
import argparse
import json
from pathlib import Path
import random
import subprocess
from tempfile import TemporaryDirectory

from signed_rule_case import exercise

API = "pal4.rules.stunt"
BASE = Path(__file__).resolve().parent/"pal4.base"


def vectors(modified):
    for learned in (0,1):
        for forbidden in (0,1):
            for depends in (0,7003):
                for item in (0,3011):
                    yield "stuntAccess", dict(stunt=404, learned=learned, forbidden=forbidden,
                                              skill=depends, property=item), dict(
                        allowed=int((learned,forbidden)==(1,0)),
                        needSkill=int(bool(depends)),needProp=int(bool(item)))
    rng=random.Random(1704)
    for i in range(64):
        rage=(0,1,21,2147483647)[i%4]
        money=(0,1,20,2147483647)[(i//4)%4]
        args=dict(stunt=404+i, rage=rage, money=money)
        debit=dict(rageDelta=-(rage//2 if modified else rage), moneyDelta=-money)
        for j in range(5):
            item=3000+(j%3) if (1<<j)&i else 0
            count=rng.choice([0,1,2,3,2147483647])
            args["item"+str(j)]=item
            args["count"+str(j)]=count
            debit["d"+str(j)]=-count if item else 0
        yield "stuntCharges", args, debit


def offline():
    """Node 24 runs the actual TS in memory. This is not a guest or signing test."""
    config = json.loads((BASE/"mod.json").read_bytes())
    specs = config["provides"][API]["structured"]
    if "src/stunt.ts" not in config["scriptParts"] or config["version"]!="1.9.0":
        raise ValueError("stunt source not included")
    cases = list(vectors(False))
    if set(specs) != {m for m, _, _ in cases}:
        raise ValueError("coverage mismatch")
    calls = []
    for name, args, _ in cases:
        if set(args) != set(specs[name]["input"]):
            raise ValueError(name)
        calls.append(name+"("+json.dumps(args)+")")
    source = (BASE/"src/stunt.ts").read_text(encoding="utf8")
    source += "\nconsole.log(JSON.stringify(["+",".join(calls)+"]))"
    results = json.loads(subprocess.check_output(["node","--input-type=commonjs-typescript"],
                                                input=source.encode(), timeout=30))
    for (name, args, expected), actual in zip(cases, results, strict=True):
        if not isinstance(expected, dict):
            expected = {"value":expected}
        if set(actual) != set(specs[name]["output"]) or actual != expected:
            raise ValueError((name,args,actual,expected))
    print("PASS:", len(cases), "stunt TS vectors (not host execution)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path, nargs="?")
    parser.add_argument("official", type=Path, nargs="?")
    parser.add_argument("--profiles", type=Path)
    parser.add_argument("--offline", action="store_true")
    args = parser.parse_args()
    if args.offline:
        if args.host or args.official or args.profiles:
            parser.error("--offline cannot run a host")
        offline()
    elif not args.host or not args.official:
        parser.error("specify host and official or --offline")
    else:
        with TemporaryDirectory() as folder:
            exercise(args.host.resolve(), args.official.resolve(), Path(folder), args.profiles,
                     api=API, extension="test.stunt", method="stuntCharges", vectors=vectors,
                     provider_source=(BASE/"src/stunt.ts").read_text(encoding="utf8").replace(
                         "rageDelta:-x.rage", "rageDelta:-Math.trunc(x.rage/2)"),
                     alternate="""function alternate(x:any) {
    return {rageDelta:-Math.trunc(x.rage/2), moneyDelta:-x.money,
            d0:x.item0?-x.count0:0,d1:x.item1?-x.count1:0,d2:x.item2?-x.count2:0,
            d3:x.item3?-x.count3:0,d4:x.item4?-x.count4:0};
}""")
