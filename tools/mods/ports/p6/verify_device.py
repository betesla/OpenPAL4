"""Check retained Android receipts and runtime logs. Never operate on the device."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile


def check(ok, message):
    if not ok:
        raise ValueError(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ("logs", "live", "apk"):
        parser.add_argument("--" + field, type=Path, required=True)
    args = parser.parse_args()
    digest = json.loads((args.live / "apply.json").read_bytes())["lockSha256"]
    lock = json.loads((args.live / "profile.lock").read_bytes())
    packages = {name: entry["digest"] for name, entry in lock["packages"].items()}
    with zipfile.ZipFile(args.apk) as apk:
        index = json.loads(apk.read("assets/mods/index.json"))
        check(len(packages) == 6 and set(packages) == set(index["trialProfile"]) | {index["base"]},
              "Unexpected trial profile")
        for name, expected in packages.items():
            package = apk.read(f"assets/mods/packages/{name}.p4mod")
            check(hashlib.sha256(package).hexdigest() == expected, name)
        for slot in range(10, 15):
            check(apk.getinfo(f"assets/mods/{slot}.dat").file_size > 0, str(slot))

    def log(name, slot, scene, *markers):
        text = (args.logs / f"device-{name}.log").read_text(encoding="utf-8", errors="replace")
        at = 0
        for value in (f"save loaded slot={slot} scene={scene} ", *markers):
            pos = text.find(value, at)
            check(pos >= 0, f"{name}: missing or out of order: {value}")
            at = pos + len(value)
        for value in ("stage rejected:", "story node rejected", "story node operation failed", "fatal="):
            check(value not in text, f"{name}: {value}")
        return text

    for slot, actor in [(10, "106"), (11, "107")]:
        log(actor, slot, "M01/1")
        status = json.loads((args.logs / f"device-{actor}.json").read_bytes())
        check(status["lockSha256"] == digest, f"{actor}: not the PC lock")
        check(packages == {name: p["digest"] for name, p in status["packages"].items()}, "wrong package")
        model = f"actors/palactor/{actor}/{actor}.dff"
        check(status["dffOwners"][model] == "local.lm107_compact", model)
    log("trial", 12, "M10/1", "story node enter=story/nodes/trial", "dtrial_",
        "content room enter=beifeng7p.dream_trial/chamber", "content room shot=001")
    venue = log("feast", 13, "Q04/CN11", "venue notice", "instance=attachment0",
                "stage audio started", "venue commit owner=local.feast", "stage audio rendered",
                "action=stop", "view/observer lease", "view/observer mask submitted", "view/observer release")
    charges = re.findall(r"venue commit owner=local.feast .*?amount=(\d+) before=(\d+) after=(\d+) base=(\d+)", venue)
    check(len(charges) == 1, "expected one confirmed booking")
    amount, before, after, base = map(int, charges[0])
    check(amount > 0 and before == base == 50000 and after == before - amount, "ledger mismatch")
    route = log("flight", 14, "M13/1", "view/modal DEM 2049x1537", "view/modal carrier=",
                "view/control action=1", "view/modal release", "Loaded original arena resources Q03/Q03S")
    check(route.count("view/modal release") == 1 and "view/modal fallback" not in route, "route error")
    print(f"PASS: 5 Android slots, {len(packages)} packages, {len(lock['resources'])} resources, lock={digest}")


if __name__ == "__main__":
    main()
