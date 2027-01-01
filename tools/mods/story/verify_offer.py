"""Exercise Ctrl+B in isolated, paused VK. No PAL4_TEST_BUY_OFFER shortcut."""
import argparse
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "dev"))
from player import Player, atomic, require


def exercise(args, slot, funded):
    folder = args.output / ("funded" if funded else "poor")
    folder.mkdir()
    preview = Player(folder, args.exe, args.data, slot)
    plan = json.loads((args.profile / "plan.json").read_bytes())
    events = []
    try:
        first = preview.start(dict(root=str(args.profile), digest=plan["lockSha256"]))
        # The map-name prompt owns the hint channel immediately after loading.
        preview.send("resume", frames=66)
        for i in range(3):
            state = preview.send("resume", frames=3, inspectOffer=True)
            frame = preview.root / state["capture"]
            require(state["paused"] and frame.is_file() and state["frame"] > first["frame"],
                    "offer.capture", str(state))
            lines = (preview.root / "logs/runtime.log").read_text("utf-8", errors="replace")
            hints = re.findall(r"layer inspect id=(\d+) confirm=(\d) armed=(\d) base=(\d+)", lines)
            balances = re.findall(r"layer shop base=(\d+) money=(\d+) item=(\S+) attack=(\d+)", lines)
            require(len(hints) == i+1 and len(balances) == i+2, "offer.shortcut",
                    f"Expected one new prompt and projection after press {i+1}: {hints=} {balances=}")
            ident, confirmed, armed, base = map(int, hints[-1])
            original, money, item, attack = balances[-1]
            bought = funded and i > 0
            require(confirmed == int(funded and i == 1) and armed == int(funded and i == 0)
                    and int(original) == base == (1000 if funded else 60)
                    and int(money) == base - (200 if bought else 0)
                    and int(attack) == (50 if bought else 0) and (item != "null") == bought,
                    "offer.transaction", f"{hints=} {balances=}")
            events.append(dict(frame=state["frame"], capture=str(frame), prompt=ident, base=base,
                               visible=int(money), attack=int(attack), armed=armed, confirmed=confirmed))
            first = state
        # The route opens combat just after the prompts. Ctrl+B must no
        # longer reach the shop, even if the previous prompt is still live.
        fight = preview.send("resume", frames=32)
        require(fight["scene"]["state"] == 3, "offer.combat", str(fight["scene"]))
        end = preview.send("resume", frames=2, inspectOffer=True)
        log = (preview.root / "logs/runtime.log").read_text("utf-8", errors="replace")
        require(end["scene"]["state"] == 3 and log.count("layer inspect id=") == 3
                and log.count("layer shop base=") == 4, "offer.blocked", "Offer reached in battle")
        preview.verify_inputs()
    finally:
        preview.close()
    return events


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for key in ("exe", "data", "slot", "poor", "profile", "output"):
        cli.add_argument("--"+key, required=True, type=Path)
    a = cli.parse_args()
    a.output.mkdir(parents=True, exist_ok=False)
    evidence = dict(funded=exercise(a, a.slot, True), poor=exercise(a, a.poor, False))
    atomic(a.output / "evidence.json", evidence)
    print({name: [e["visible"] for e in events] for name, events in evidence.items()})
