"""Offline differential test against a freshly signed official base and a local service hook."""
import argparse
from pathlib import Path
import struct
from tempfile import TemporaryDirectory

from signed_rule_case import exercise


def f32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def vectors(modified):
    yield "settleScore", dict(stat=1, increment=4294967295, weight=4294967295), 1
    for score, limit, result in [(11, 10, 10), (0xfffffff7, 0xfffffff9, 0xfffffff9),
                                 (0, 1, 1), (2, 10, 2)]:
        yield "settleLimit", dict(stat=3, score=score, limit=limit), result
    for score in [-1, 0, 1]:
        yield "settleThreshold", dict(rank=3, score=score, threshold=0), int(score > 0)
    yield "settleCoins", dict(previous=3, low=10, high=20, roll=999), 3+(999*f32(.001)*10+10)
    yield "settleMonsterExperience", dict(previous=4294967294, gain=7), 5
    for roll, probability in [(500, .5), (1, f32(.001)), (0, 0), (999, 1)]:
        yield "settleDrop", dict(slot=3, item=3000, roll=roll, probability=probability), int(
            roll*f32(.001) <= probability)
    for rank, (row, factor) in enumerate([([4,3,2,1,5,6],1.9), ([3,2,1,6],1.6),
                                          ([2,1,6],1.3), ([1],1), ([],1)]):
        result = dict(count=len(row), multiplier=f32(factor))
        result.update({f"t{i}": t for i,t in enumerate(row+[0]*(6-len(row)))})
        yield "settleRank", dict(rank=rank), result
    for full in [0, 1]:
        yield "settlePool", dict(type=1, count=3, roll=999, fullPool=full), 1+full
    for flags in range(8):
        ready, inactive, focus = flags & 1, (flags>>1) & 1, (flags>>2) & 1
        args = dict(slot=1, level=2, amount=16777217, ready=ready, inactive=inactive, focus=focus,
                    reserveFactor=f32(.7), inactiveFactor=f32(.3), focusBonus=f32(.1))
        result = f32(args["amount"])
        if not ready:
            result = f32(args["reserveFactor"]*result)
        if inactive:
            result = f32(args["inactiveFactor"]*result)
        if focus:
            result = f32((1+args["focusBonus"])*result)
        yield "settleExperience", args, args["amount"]+1 if modified else result


def run(host, official, tmp, profiles=None):
    exercise(host, official, tmp, profiles, api="pal4.rules.settlement",
             extension="test.settlement", method="settleExperience", vectors=vectors,
             alternate="function alternate(x:{amount:number}):{value:number} { return {value:x.amount+1}; }")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("official", type=Path)
    parser.add_argument("--profiles", type=Path, help="write two isolated profiles into a new directory")
    args = parser.parse_args()
    with TemporaryDirectory() as root:
        run(args.host.resolve(), args.official.resolve(), Path(root), args.profiles)
