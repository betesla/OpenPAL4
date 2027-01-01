"""Single-variable cold-start A/B/A on private, signed VK sessions."""
import argparse
import json
from pathlib import Path
import shutil
import sys
import uuid

from verify_draws import check, verify

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS / "dev"))
sys.path.insert(0, str(TOOLS))
from player import Player, atomic
from evidence import snapshot, settlement, verify_image
from story.prepare import run
from PIL import ImageChops


def compare(a):
    source = a.sets / "four"
    keys = json.loads((source / "trust.json").read_bytes())
    a.output.mkdir(parents=True, exist_ok=False)
    sets = a.output / "sets"
    reports = []
    for name in ("classic", "costume", "restored"):
        mods = ["demo.costume"] if name == "costume" else []
        profile = sets / name
        library = profile / "library"
        library.mkdir(parents=True)
        # Installed bytes and trusted authors stay identical across all three.
        for package in ["pal4.base", "demo.costume"]:
            shutil.copyfile(source / "library" / (package + ".p4mod"), library / (package + ".p4mod"))
        atomic(profile / "trust.json", {k: keys[k] for k in ("pal4.base", "demo.costume")})
        atomic(profile / "profile.json", dict(base="pal4.base", enabled=mods))
        plan = run([a.host, "plan", library, profile / "trust.json", profile / "profile.json"])
        atomic(profile / "plan.json", plan)
        (profile / "profile.lock").write_text(json.dumps(plan["lock"], sort_keys=True, separators=(",", ":")),
                                               encoding="utf-8")
        dest = a.output / name
        dest.mkdir()
        player = Player(dest, a.exe, a.data, a.slot)
        try:
            start = player.start(dict(root=str(profile), digest=plan["lockSha256"]))
            initial = snapshot(player, start, dest / "initial.png")
            ident = uuid.uuid4().hex
            hit = player.send("replay", hits=1, runId=ident)
            atomic(dest / "hit.json", hit)
            check(hit["runId"] == ident and hit["scene"]["state"] == 3, name, "stale replay")
            combat = snapshot(player, hit, dest / "combat.png")
            player.check_display()
            player.verify_inputs()
            events = [json.loads(x) for x in (player.root / "hits.jsonl").read_bytes().splitlines()]
            record = settlement(player.root, ident, [e for e in events if e["event"] == "hit" and e["runId"] == ident])
            reports.append(dict(name=name, inputs=player.inputs, lock=plan["lockSha256"],
                                initial=initial, combat=combat, settlement=record))
        finally:
            player.close()
        contexts = verify(sets, a.output, name)
        check({"scene", "combat"} <= contexts, name, "missing exploration or combat draw")
    before, enabled, after = reports
    check(before["lock"] == after["lock"] != enabled["lock"], "lock", "unexpected A/B/A")
    for key in ("inputs", "settlement"):
        check(before[key] == enabled[key] == after[key], key, "cosmetic changed gameplay")
    differences = {}
    for key in ("initial", "combat"):
        images = [verify_image(item[key]) for item in reports]
        check(len({image.size for image in images}) == 1, key, "capture size changed")
        differences[key] = {name: ImageChops.difference(images[0], image).getbbox()
                            for name, image in zip(("enabled", "restored"), images[1:])}
    atomic(a.output / "comparison.json", dict(runs=reports, differenceBounds=differences))
    print(json.dumps(differences))
    if a.exact:
        for key, bounds in differences.items():
            check(bounds["enabled"] and not bounds["restored"], key, "pixel A/B/A not demonstrated")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("host", "sets", "exe", "data", "slot", "output"):
        parser.add_argument("--" + arg, required=True, type=Path)
    parser.add_argument("--exact", action="store_true", help="require changed B and pixel-identical A captures")
    compare(parser.parse_args())
