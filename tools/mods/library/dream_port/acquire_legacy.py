"""Capture authentic before/after-battle schema 2 saves with an installed old port."""
import argparse
import json
from pathlib import Path
import sys


def acquire(args):
    sys.path.insert(0, str(args.p8_tools))
    import p8_live as live

    check = live.check
    owner = live.ID
    check(not args.out.is_relative_to(live.wine.REPO), "private output required")
    lock = json.loads((args.profile / "profile.lock").read_bytes())
    signer = json.loads((args.profile / "trust.json").read_bytes())[owner]
    version = lock["packages"][owner]
    check(lock["order"] == [lock["base"], owner] and version["version"] == "0.2.1",
          "expected the prior port and base only")
    check(live.wine.sha(args.profile / "library" / (owner + ".p4mod")) == version["digest"],
          "not the pinned edition")
    source = args.slot.read_bytes()
    raw = live.nonfull(source)
    expected = live.vitals(raw)
    args.out.mkdir(parents=True, exist_ok=False)
    seed = args.out / "seed.dat"
    seed.write_bytes(raw)
    report = dict(archive=version, signer=signer, lock=live.wine.sha(args.profile / "profile.lock"))
    settlement = "story settlement owner=" + owner + " fresh=1"
    for label, stop in (("interrupt", live.ROOM), ("victory", settlement)):
        log, save = live.play(args, label, args.profile, seed, stop, expected)
        base, rows, _ = live.directory(save)
        check(live.vitals(base) == expected, "modified main character stats")
        cp = rows["checkpoint"][live.TRIAL]
        check(cp["label"] == "threshold" and cp["schema"] == 2 and cp["story"] == 61002,
              "missing original threshold")
        check("story recovery published" in log, "no recovery published")
        if label == "victory":
            check(log.count(settlement) == 1 and "story node battle=" in log and
                  "story node result=win" in log, "expected one real victory")
            check(rows["encounter"]["dream_guardian"] == dict(
                node=live.TRIAL, participants=[1001],
                effects=dict(ticket="dream_guardian", experience=3600)), "incorrect award")
        else:
            check("encounter" not in rows and settlement not in log, "unexpected early settlement")
        report[label] = dict(checkpoint=cp, sha256=live.wine.sha(save))
    check(report["interrupt"]["checkpoint"]["flow"] == report["victory"]["checkpoint"]["flow"],
          "the two routes are unrelated")
    check(source == args.slot.read_bytes(), "original trial slot changed")
    (args.out / "report.json").write_text(json.dumps(report, indent=2), encoding="utf8")
    print("PASS", version, signer)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ("exe", "data", "profile", "slot", "out", "p8-tools"):
        parser.add_argument("--" + field, type=lambda s: Path(s).resolve(), required=True)
    parser.add_argument("--timeout", type=int, default=900)
    parser.add_argument("--audio", default="null")
    acquire(parser.parse_args())
