"""Check public growth formulas, or exercise signed packages through a private host session."""
import argparse
import json
from pathlib import Path
import random
import subprocess
from tempfile import TemporaryDirectory

from signed_rule_case import exercise

API = "pal4.rules.growth"
BASE = Path(__file__).resolve().parent/"pal4.base"


def vectors(modified):
    role = 1001
    rng = random.Random(741)
    for size in range(1, 9):
        for best in (3, 12, 100):
            for xp in (-1, 0, 40, 41, 99, 2147483647):
                rows = [(rng.choice((1, 2, 12, 12, 99, 100)), rng.choice((0, 40, 41, 100)))
                        for _ in range(size)]
                args = dict(role=role, experience=xp, best=best, count=size)
                for i, (level, threshold) in enumerate(rows+[(0, 999)]*(8-size)):
                    args["l"+str(i)], args["x"+str(i)] = level, threshold
                # Lexicographic minimum preserves the earliest tie.
                _, winner = min(((level, i) for i, (level, limit) in enumerate(rows)
                                 if level < best and limit > xp), default=(best, -1))
                yield "growthSelect", args, winner
    for threshold in (1, 100, 2147483647):
        yield "growthUpper", dict(role=role, level=3, threshold=threshold), threshold-1
    for xp in (-1, 43, 50, 56, 99):
        yield "growthCarry", dict(role=role, level=3, experience=xp, lower=43, upper=56), min(56, max(xp, 43))
    stats = dict(hp=100, rage=5, mp=75, attack=1000, defense=0, speed=3, luck=11, spirit=8)
    yield "growthStats", dict(role=role, level=1, **stats), stats
    for level in (1, 20, 99):
        for slot, maximum in ((7, 101), (9, 73), (9, 0)):
            expected = maximum//2 if modified and slot == 9 and level > 1 else maximum
            yield "growthRestore", dict(role=role, level=level, slot=slot, maximum=maximum), expected
        for required in (-1, 0, level-1, level, level+1):
            yield "growthLearn", dict(role=role, level=level, stunt=7000, required=required), int(0<required<=level)


def offline():
    """Node 24 runs the actual TS in memory. This is not a guest or signing test."""
    config = json.loads((BASE/"mod.json").read_bytes())
    specs = config["provides"][API]["structured"]
    if "src/growth.ts" not in config["scriptParts"]:
        raise ValueError("growth source not included")
    cases = list(vectors(False))
    if set(specs) != {m for m, _, _ in cases}:
        raise ValueError("coverage mismatch")
    calls = []
    for name, args, _ in cases:
        if set(args) != set(specs[name]["input"]):
            raise ValueError(name)
        calls.append(name+"("+json.dumps(args)+")")
    source = (BASE/"src/growth.ts").read_text(encoding="utf8")
    source += "\nconsole.log(JSON.stringify(["+",".join(calls)+"]))"
    results = json.loads(subprocess.check_output(["node","--input-type=commonjs-typescript"],
                                                input=source.encode(), timeout=30))
    for (name, args, expected), actual in zip(cases, results, strict=True):
        if not isinstance(expected, dict):
            expected = {"value":expected}
        if set(actual) != set(specs[name]["output"]) or actual != expected:
            raise ValueError((name,args,actual,expected))
    print("PASS:", len(cases), "growth TS vectors (not host execution)")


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
                     api=API, extension="test.growth", method="growthRestore", vectors=vectors,
                     alternate="""function alternate(x:{level:number,slot:number,maximum:number}):{value:number} {
    return {value:x.level>1 && x.slot===9 ? Math.trunc(x.maximum/2) : x.maximum};
}""")
