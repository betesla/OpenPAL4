"""Exercise real VK bag transactions and generation switches in a private M01 preview."""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/mods/dev"))
from player import Player, ProjectError, atomic, require, sha


def exercise(args):
    args.output.mkdir(parents=True, exist_ok=False)
    original = sha(args.slot.read_bytes())
    player = Player(args.output, args.exe, args.data, args.slot)
    changes = []

    def plan(name):
        root = (args.packages / name).resolve(strict=True)
        digest = json.loads((root / "plan.json").read_bytes())["lockSha256"]
        return dict(root=str(root), digest=digest)

    def lines():
        return (player.root / "logs/runtime.log").read_text("utf8", errors="replace").splitlines()

    def apply(name, attack):
        candidate = plan(name)
        prior = player.send("status")["generation"]
        offset = len(lines())
        try:
            status = player.send("apply", root=candidate["root"], expectedGeneration=prior)
        except ProjectError as error:
            require(attack is None and error.diagnostic["code"] == "chapter.restart" and
                    player.send("status")["generation"] == prior, "overlay.apply", str(error.diagnostic))
            changes.append(dict(name=name, rejected="chapter.restart", generation=prior))
            return
        require(attack is not None and status["generation"] == prior + 1 and
                status["lockSha256"] == candidate["digest"], "overlay.plan", name)
        state = player.send("resume", frames=3)
        log = [line for line in lines()[offset:] if line.startswith(("layer ", "SAVE_LAYER_"))]
        require(any(line.startswith("layer remount ") and line.endswith("attack=" + str(attack))
                    for line in log), "overlay.projection", str(log))
        if attack:
            require(any("base=1000 money=800" in line and "attack=50" in line for line in log),
                    "overlay.receipt", str(log))
        else:
            require(any("package=demo.blade reason=missing" in line for line in log),
                    "overlay.missing", str(log))
        changes.append(dict(name=name, generation=status["generation"], lock=status["lockSha256"],
                            attack=attack, frame=state["frame"], lines=log))

    try:
        player.start(plan("return"))
        player.send("resume", frames=66)
        for _ in range(2):
            player.send("resume", frames=3, inspectOffer=True)
        require(any("layer shop base=1000 money=800" in s and "attack=50" in s for s in lines()),
                "overlay.purchase", "real bag purchase missing")
        apply("mobile", 0)
        apply("base", 0)
        apply("return", 50)
        apply("pc", None)
        apply("mobile", 0)
        apply("return", 50)
        player.verify_inputs()
        require(sha(args.slot.read_bytes()) == original, "overlay.slot", "input changed")
        atomic(args.output / "evidence.json", dict(source=original, pid=player.process.pid,
               display=player.check_display(), transitions=changes))
        print("PASS same chapter: real purchase, detach/reattach twice, unchanged base, story reload rejected")
    finally:
        player.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("exe", "data", "slot", "packages", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    exercise(parser.parse_args())
