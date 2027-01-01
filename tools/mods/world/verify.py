"""Whole-process world replay. Only disposable copies can acquire test saves."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from prepare import plan


def require(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def request(item):
    if item in ("east", "west", "north", "south"):
        return {"op":"move", "direction":item}
    return {"op":item}


def run(world, root, actions, *, refused=False):
    commands = [json.dumps(request(item)) for item in actions]
    child = subprocess.run([world, root], input=("\n".join(commands)+"\n").encode(),
                           capture_output=True, timeout=45)
    replies = [json.loads(line) for line in child.stdout.splitlines()]
    if refused:
        require(child.returncode and len(replies) == 1 and replies[0]["ok"] is False, replies)
        return
    require(child.returncode == 0 and len(replies) == len(commands)+1, (child.returncode, child.stderr, replies))
    require(replies[0]["ok"] and replies[0]["data"]["world"] == "lantern.isle", replies[0])
    require(replies[-1] == {"ok":True, "data":{"closed":True}}, replies[-1])
    return replies


def checked(world, root, actions):
    replies = run(world, root, [*actions, "exit"])
    for reply in replies:
        require(reply["ok"], reply)
    return [r["data"] for r in replies[:-1]]


def verify(host, world, source, root):
    for name in ("profile.json", "profile.lock", "trust.json"):
        shutil.copyfile(source / name, root / name)
    library = root / "library"
    shutil.copytree(source / "library", library)
    require(sorted(f.stem for f in library.iterdir()) == ["lantern.isle", "lantern.log"], "unexpected package")
    route = ["east","east","interact","west","west","south","south","east","east","east"]
    journey = checked(world, root, ["north", *route, "attack", "save"])
    require(journey[0]["view"]["x"] == journey[1]["view"]["x"] == 1 and journey[1]["view"]["y"] == 1,
            "wall not respected")
    require(journey[4]["view"]["light"] == 1 and journey[4]["view"]["tiles"][1][3] == ".", "lamp")
    battle = journey[-1]
    require(battle["view"]["mode"] == "battle" and battle["view"]["enemyHp"] == 6
            and battle["view"]["hp"] == 9 and battle["journal"] == {"lantern.log":1}, battle)
    slot = root / "saves" / "world.dat"
    original = slot.read_bytes()
    require(original.startswith(b"P4LAY001") and b"lantern.log" in original, "layer archive")

    # Reject overwriting unseen or corrupt files even when a fresh process has valid gameplay.
    slot.write_bytes(original[:-1] + bytes([original[-1] ^ 1]))
    bad = run(world, root, ["east","load","status","save","exit"])
    require(not bad[2]["ok"] and bad[1]==bad[3] and not bad[4]["ok"], "bad load mutated state")
    require(slot.read_bytes()[:-1] == original[:-1] and slot.read_bytes() != original, "overwritten")
    slot.write_bytes(original)

    # Completely remove the optional signed package. Preserve its opaque save payload.
    journal = library / "lantern.log.p4mod"
    backup = root / journal.name
    journal.rename(backup)
    plan(host, root, False)
    alone = checked(world, root, ["load","attack","save"])
    require(alone[1]["view"] == battle["view"] and alone[1]["layers"] == 0, "base-only restore")
    require(alone[-1]["view"]["enemyHp"] == 3 and b"lantern.log" in slot.read_bytes(), "suspended layer")
    backup.rename(journal)
    plan(host, root, True)
    ending = checked(world, root, ["load","attack","east","east","east","interact","save"])
    require(ending[1]["journal"] == battle["journal"], "opaque layer not restored")
    require(ending[2]["view"]["tiles"][3][4]=="." and ending[2]["view"]["hp"]==6, "enemy")
    require(ending[-1]["view"]["mode"]=="won" and ending[-1]["journal"]=={"lantern.log":7}, ending[-1])
    require(checked(world, root, ["load"])[-1]==ending[-1], "process restart")
    lost = checked(world, root, ["south","south","east","east","east",*(["attack"]*4)])
    require(lost[-1]["view"]["mode"]=="lost" and lost[-1]["view"]["hp"]==0, "loss")

    world_package = library / "lantern.isle.p4mod"
    package = world_package.read_bytes()
    world_package.write_bytes(package[:-1] + bytes([package[-1] ^ 1]))
    run(world, root, [], refused=True)
    world_package.unlink()
    run(world, root, [], refused=True)
    print(json.dumps({"world":"lantern.isle", "lock":ending[-1]["lock"],
                      "engine":hashlib.sha256(world.read_bytes()).hexdigest(),
                      "victory":True,"loss":True,"suspend":True,"relaunch":True,"invalidRejected":True}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("host", "world", "root"):
        parser.add_argument("--"+key, required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        verify(args.host, args.world, args.root, Path(temp))
