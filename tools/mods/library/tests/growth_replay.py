"""Two-sided M01 regression for a signed, isolated MP-on-level-up replacement."""
import argparse
import hashlib
import json
from pathlib import Path
from compare_battle import inspect, read, require
from party.fixture import PIN, parse, sha, word


def boundary(data):
    # The known opening slot has two role-1001 copies (basic and current).
    require(hashlib.sha256(data).hexdigest() == PIN, "unrelated private DAT")
    parse(data, 1)
    field = word(1) + word(13) + b"CA_EXPERIENCE"
    key = field + word(90)
    segments = data.split(b"PR_SERIALIZE_FLAG")
    require(data.count(key) == segments[1].count(key) == 2, "unexpected XP layout")
    edited = data.replace(key, field + word(120))
    parse(edited, 1)
    require(sum(a != b for a, b in zip(data, edited, strict=True)) == 2, "unrelated edits")
    return edited


def verify(a, edited):
    expected = hashlib.sha256(edited).hexdigest()
    records = []
    for variant in ("stock", "replacement"):
        profile = a.profiles / variant
        lock = read(profile / "profile.lock")
        enabled = read(profile / "profile.json")["enabled"]
        require(enabled == ([] if variant == "stock" else ["test.growth"]), "wrong profile")
        require(variant == "stock" or lock.get("saveBranch"), "unisolated provider")
        windows = inspect(a.pc / variant, profile, False)
        android = inspect(a.android / variant, profile, True)
        require(windows == android and windows["source"] == expected and windows["combatSeed"] == 1,
                "wrong data or platform mismatch")
        before, = windows["before"]["players"]
        after, = windows["after"]["players"]
        require(before["role"] == after["role"] == 1001 and before["experience"] == 120
                and before["mp"] == 33 and after["experience"] == 150 and after["hp"] == 306,
                "did not reach the original level-3 row")
        records.append(windows)
    left, right = records
    for record in records:
        record.pop("lock")
    original, alternate = [r["after"]["players"][0].pop("mp") for r in records]
    require((original, alternate) == (36, 18) and left == right, "unexpected differences")
    print(json.dumps(dict(source=expected, experience=[120, 150], hp=306, stock=original,
                          replacement=alternate, platforms=["windows", "android"])))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("slot", type=Path)
    p.add_argument("fixture", type=Path)
    for key in ("profiles", "pc", "android"):
        p.add_argument("--" + key, type=Path)
    args = p.parse_args()
    content = boundary(args.slot.read_bytes())
    if any((args.profiles, args.pc, args.android)):
        require(all((args.profiles, args.pc, args.android)), "verification requires both players and plans")
        require(args.fixture.read_bytes() == content, "fixture changed")
        verify(args, content)
    else:
        require(not args.fixture.resolve().is_relative_to(Path(__file__).resolve().parents[4]),
                "private data must stay outside checkout")
        with args.fixture.open("xb") as out:
            out.write(content)
        print(sha(args.fixture))
