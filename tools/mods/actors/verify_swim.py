"""Cold VK replays against actual installed generations, never the source ZIP."""
import argparse
import json
from pathlib import Path
import sys
import uuid

from PIL import ImageChops
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"dev"))
from player import Player, atomic
from evidence import snapshot, settlement, verify_image


def check(value, message):
    if not value:
        raise RuntimeError(message)


def play(args, case, name, digest, model, *, owner="demo.swim", resource_lock=None):
    folder = args.output / (name + "-" + model)
    folder.mkdir()
    slot = args.fixture / "save" / ("10.dat" if model == "106" else "11.dat")
    player = Player(folder, args.exe, args.data, slot)
    try:
        initial = player.start(dict(root=case["root"], digest=case["lockSha256"]))
        field = snapshot(player, initial, folder/"field.png")
        check(initial["scene"]["state"] == 1, "not in exploration")
        # Capture the idle pose before the spell emits randomly seeded visual
        # particles. Keep the hit frame as separate gameplay evidence below.
        pose = player.send("resume", frames=206-initial["frame"])
        check(pose["frame"]==206 and pose["scene"]["state"]==3,"missing battle pose")
        battle = snapshot(player, pose, folder/"battle.png")
        tag = uuid.uuid4().hex
        result = player.send("replay", hits=1, runId=tag)
        check(result["runId"] == tag and result["scene"]["state"] == 3, "missing hit")
        attack = snapshot(player, result, folder/"attack.png")
        lines = [json.loads(line) for line in (player.root/"hits.jsonl").read_bytes().splitlines()]
        hits = [e for e in lines if e["event"] == "hit" and e["runId"] == tag]
        settled = settlement(player.root, tag, hits)
        check(any(1003 in (r["sourceRole"],r["targetRole"]) for r in settled), "Mengli absent")
        player.verify_inputs()
        log = (player.root/"logs/runtime.log").read_text("utf-8", errors="replace")
        check("save loaded slot=0 scene=M01/1 leader=2" in log, "wrong leader")
        assets = [e for e in lines if e["event"]=="actor.asset"]
        check(bool(assets)==bool(digest), "unexpected actor overlay")
        keys = sorted(set(a["key"] for a in assets))
        if digest:
            # A chapter can preload another costume before selecting the leader's model.
            # Check every asset against its own trusted package, not just the visible one.
            for asset in assets:
                expected_owner, expected_digest = owner, digest
                if resource_lock is not None:
                    expected_owner = resource_lock["resources"][asset["key"]]
                    expected_digest = resource_lock["packages"][expected_owner]["digest"]
                check(asset["lock"]==case["lockSha256"] and asset["digest"]==expected_digest
                      and asset["source"]==expected_owner, "wrong owner, generation or digest: "+asset["key"])
            prefix = "actors/palactor/"+model+"/"
            check(all(a["source"]==owner and a["digest"]==digest
                      for a in assets if a["key"].startswith(prefix)), "split model family")
            required = [model+".dff",model+"_shadow.dff","c01.anm","c02.anm","z01.anm"]
            required += ["lm107"+name+".png" for name in ("top","body","short","bow","shoe","tie")]
            check(all(prefix+k in keys for k in required), "missing bundle member: "+str(keys))
        receipt = dict(model=model, stage=name, pid=player.process.pid, inputs=player.inputs,
                       digest=digest, owner=owner if digest else None,
                       lock=case["lockSha256"], assets=keys, settlement=settled,
                       display=player.check_display(), field=field, battle=battle,
                       attack=attack, frames=[initial["frame"],pose["frame"],result["frame"]])
        atomic(folder/"proof.json",receipt)
        print(name, model, receipt["pid"], len(keys), receipt["frames"], flush=True)
        return receipt
    finally:
        player.close()


def compare(left,right):
    check(left["inputs"]==right["inputs"] and left["settlement"]==right["settlement"]
          and left["frames"]==right["frames"], "cosmetic changed inputs, settlement or timing")
    delta = {}
    for key in ("field","battle","attack"):
        a, b = verify_image(left[key]), verify_image(right[key])
        diff = ImageChops.difference(a,b)
        r,g,b = diff.split()
        delta[key] = dict(bounds=diff.getbbox(),pixels=sum(ImageChops.lighter(ImageChops.lighter(r,g),b).histogram()[1:]))
    return delta


def verify(args):
    receipt = json.loads(args.receipt.read_bytes())
    args.output.mkdir(parents=True,exist_ok=False)
    runs, comparisons = {}, {}
    for model in args.models:
        runs[model] = {}
        stages = dict(base=None, v1=0, v2=1, rollback=0, uninstalled=None)
        pairs = [("base","v1"),("base","v2"),("v1","v2"),("v1","rollback"),("base","uninstalled")]
        if "reinstalled" in receipt:
            stages["reinstalled"]=1
            pairs.append(("v2","reinstalled"))
        for stage, index in stages.items():
            digest = None if index is None else receipt["feeds"][index]["sha256"]
            runs[model][stage]=play(args,receipt[stage],stage,digest,model)
        for a,b in pairs:
            before, after = runs[model][a], runs[model][b]
            diff = compare(before,after)
            comparisons[model+"-"+a+"-"+b]=diff
            poses=[diff["field"]["pixels"],diff["battle"]["pixels"]]
            if b in ("uninstalled","rollback","reinstalled"):
                check(before["lock"]==after["lock"] and not any(poses), f"{model} {a} {b} restore failed: {diff}")
            elif a=="base":
                check(all(poses), "no outfit change")
            print(model,a,b,diff,flush=True)
    atomic(args.output/"comparison.json",dict(runs=runs,comparisons=comparisons))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for key in ("exe","data","fixture","receipt","output"):
        cli.add_argument("--"+key,type=Path,required=True)
    cli.add_argument("--models",nargs="+",choices=("106","107"),default=["106","107"])
    verify(cli.parse_args())
