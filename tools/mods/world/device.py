"""Prepare a new private shell fixture or verify pulled receipts. Does not invoke adb."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import zlib


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def stage(args):
    root = args.output
    root.mkdir(parents=True, exist_ok=False)
    for src, name in [(args.probe, "probe"), (args.cli, "world_cli"), (args.slot, "22.dat")]:
        shutil.copyfile(src, root / name)
    if args.libcxx:
        shutil.copyfile(args.libcxx, root / "libc++_shared.so")
    for src, sub, ids in [(args.mobile, "mobile", ("pal4.base", "demo.wardrobe")),
                          (args.world, "world", ("lantern.isle", "lantern.log"))]:
        dest = root / sub
        (dest / "library").mkdir(parents=True)
        for item in ("trust.json", "profile.json", "profile.lock"):
            shutil.copyfile(src / item, dest / item)
        for package in ids:
            name = package + ".p4mod"
            shutil.copyfile(src / "library" / name, dest / "library" / name)
    paths = ["probe", "world_cli", "22.dat"]
    if args.libcxx:
        paths.append("libc++_shared.so")
    for name in ("mobile", "world"):
        paths.extend(name + "/" + f for f in ("trust.json", "profile.json", "profile.lock"))
        paths.extend(sorted(p.relative_to(root).as_posix() for p in (root / name / "library").glob("*.p4mod")))
    (root / "input.sha256").write_bytes("".join(
        sha((root / name).read_bytes()) + "  " + name + "\n" for name in paths).encode())
    shutil.copyfile(Path(__file__).with_name("run.sh"), root / "run.sh")
    script = root / "run.sh"
    script.write_bytes(script.read_bytes().replace(b"\r\n", b"\n"))
    print(json.dumps({"scope":"shell-only", "fixture":sha((root / "input.sha256").read_bytes())}))


def archive(data):
    require(data.startswith(b"P4LAY001") and zlib.crc32(data[:-4]) == struct.unpack_from("<I", data, len(data)-4)[0],
            "archive CRC")
    pos = 8

    def number():
        nonlocal pos
        n, = struct.unpack_from("<I", data, pos)
        pos += 4
        return n

    def blob():
        nonlocal pos
        size = number()
        pos += size
        require(pos <= len(data)-4, "field bounds")
        return data[pos-size:pos]

    world, lineage, snapshot, parent, lock, base, preview, runtime = (blob() for _ in range(8))
    return dict(world=world, lineage=lineage, snapshot=snapshot, parent=parent, lock=lock,
                base=base, preview=preview, runtime=runtime, layers=data[pos:-4])


def check(args):
    root, receipts = args.input, args.receipts
    def lock_digest(profile):
        data = json.loads((root / profile / "profile.lock").read_bytes())
        return sha(json.dumps(data, ensure_ascii=False, sort_keys=True, separators=(",",":")).encode())
    world_lock = lock_digest("world")
    expected = {line.split()[1]:line.split()[0] for line in (root / "input.sha256").read_text().splitlines()}
    actual = {line.split()[1]:line.split()[0] for line in (receipts / "input.sha256").read_text().splitlines()}
    require(actual == expected and all(sha((root / name).read_bytes()) == value for name, value in expected.items()),
            "different packages or modified input")
    report = json.loads((receipts / "layer.json").read_bytes())
    before = (root / "22.dat").read_bytes()
    after = (receipts / "23.dat").read_bytes()
    require(report["ok"] and report["input"] == sha(before) and report["output"] == sha(after), "file receipt")
    first, branch = archive(before), archive(after)
    require(first["world"] == branch["world"] == b"pal4.base" and first["lineage"] == branch["lineage"] and
            branch["parent"] == first["snapshot"] != branch["snapshot"], "branch identity")
    require(all(first[k] == branch[k] for k in ("preview", "runtime", "layers")), "opaque bytes changed")
    require(report["suspended"] and report["before"] == report["after"] and report["appearance"]["role"] == 1001
            and report["appearance"]["appearance"] == "demo.wardrobe/traveller", "layer projection")
    require(sha(first["base"]) == report["baseBefore"] != report["baseAfter"] == sha(branch["base"]) and
            report["advanced"] == report["elapsed"] + 1, "game data")
    require(report["lock"] == lock_digest("mobile") == branch["lock"].decode(), "mobile lock")

    def replies(name, count):
        lines = [json.loads(line) for line in (receipts / name).read_bytes().splitlines()]
        require(len(lines)==count and all(row["ok"] for row in lines) and lines[-1]["data"] == {"closed":True},
                "process responses")
        results = [line["data"] for line in lines[:-1]]
        require(all(v["world"]=="lantern.isle" and v["lock"]==world_lock for v in results),
                "different world lock")
        return results
    play, resume = replies("play.jsonl", 20), replies("resume.jsonl", 3)
    require(play[0]["view"]["mode"]=="map" and play[3]["view"]["light"]==1 and
            play[10]["view"]["mode"]=="battle" and play[13]["view"]["enemyHp"]==0, "interactive route")
    require(play[-1]["view"]["mode"]=="won" and play[-1]["view"]["hp"]==6 and
            play[-1]["journal"]=={"lantern.log":7} and play[-1]==resume[1], "world reload")
    saved = archive((receipts / "world.dat").read_bytes())
    require(saved["world"]==b"lantern.isle" and saved["lock"].decode()==world_lock
            and b"lantern.log" in saved["layers"], "world archive")
    print(json.dumps(dict(scope="headless-S4-S8", input=report["input"], output=report["output"],
                          mvar=report["mvar"], suspended=report["suspended"], opaque=sha(branch["layers"]),
                          world=play[-1]["lock"], victory=True, reload=True),sort_keys=True))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    staging = sub.add_parser("stage")
    for flag in ("slot","mobile","world","probe","cli","output"):
        staging.add_argument("--"+flag, type=Path, required=True)
    staging.add_argument("--libcxx", type=Path)
    checking = sub.add_parser("check")
    checking.add_argument("--input", type=Path, required=True)
    checking.add_argument("--receipts", type=Path, required=True)
    args = parser.parse_args()
    (stage if args.command == "stage" else check)(args)
