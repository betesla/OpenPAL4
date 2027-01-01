"""Audit a frozen P9 test run. Never manufactures inputs or launches the player."""
from pathlib import Path
import argparse
import hashlib
import json
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
BAD = "badid badfive limitOnly unknown duplicate oversize".split()
CASES = {
    "classic":1, "three":3, "four":4, "five":5, "six":6, "full":6, "heal":6, "growth":3,
    "logic":6, "manual":6, "cancel":6, "reject":6, "defeat":1, "quick":6, "swap":6,
    "duo":5, "extra":4, "legacyA":4, "legacyB":3, "nativeDemo":1, "noInput":0,
}


def doc(path):
    return json.loads(path.read_bytes())


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def game(out, name, expected, exe, lock):
    receipt = doc(out/"receipt.json")
    trace = (out/"logs/runtime.log").read_text("utf8",errors="replace")
    assert receipt["case"] == name and receipt["exe"] == exe and receipt["lock"] == lock
    assert receipt["exit"] == (5 if name == "defeat" else 0)
    assert "fatal=" not in trace and "first_runtime_failure" not in trace
    assert digest(out/"private/save/0.dat") == receipt["slot"]
    assert "desktop=3840x2160" in receipt["display"] and "saved_display_restore=skipped" in receipt["display"]
    result = {"lock":lock, "slot":receipt["slot"], "stage":receipt["stage"]}
    if name == "noInput":
        assert "battle.framework open" in trace and "battle.framework rollback" not in trace
        return result
    assert expected == receipt["stage"] == len(receipt["native"])
    rows = [json.loads(line) for line in (out/"logs/combat-inputs.jsonl").read_bytes().splitlines()]
    outcome = [r["result"] for r in rows if r.get("event") == "end_sequence"]
    assert outcome == ([0] if name == "defeat" else [1])
    result["result"] = outcome[0]
    if name in ("cancel","reject"):
        reason = "cancel" if name == "cancel" else "rollback"
        assert "battle.framework "+reason in trace and "battle.framework commit" not in trace
        result["recovery"] = reason
    elif name in ("legacyA","legacyB","manual","logic","nativeDemo","quick","swap","duo","defeat"):
        events = re.findall(r"battle.framework commit turns=(\d+) rating=(\d+) result=(\d+)", trace)
        assert len(events) == 1 and "battle.framework rollback" not in trace
        result["commit"] = dict(zip(("turns","rating","result"),map(int,events[0])))
        if name == "duo": assert " link.wake " in trace
        if name == "swap": assert " swap " in trace
        if name == "defeat":
            assert rows[-1]["observation"] == "game_over" and result["commit"]["result"] == 2
            return result
        assert result["commit"]["result"] == 1
    else:
        assert "battle.framework open" not in trace
    assert receipt["sceneReturn"]
    scene, = [r for r in rows if r.get("event") == "scene_after_combat"]
    assert [p["role"] for p in scene["players"]] == [1001]
    result.update(money=scene["money"], experience=scene["players"][0]["experience"])
    if name in ("classic","growth","full"):
        assert (result["money"],result["experience"]) == (80,120)
    elif name != "nativeDemo":
        assert (result["money"],result["experience"]) == (60,90)
    if name in ("five","six","full","heal","growth"):
        guests = {a["record_id"]:a["actor"] for r in rows for a in r.get("actors",[])
                  if a["player"] and a["record_id"] > 1004}
        assert len(guests) == {"five":1, "full":5}.get(name,2)
        result["turns"] = receipt["turns"]
        if name in ("five","six"):
            for record, actor in guests.items():
                assert actor in receipt["clicked"] and receipt["turns"][str(record)] > 0
                assert any(r.get("control_actor")==actor and r.get("target_valid") and
                           r["observation"]=="target" for r in rows)
        if name == "heal":
            actor = guests[max(guests)]
            assert any(r.get("event")=="confirm_heal_target" and r["actor"]==actor for r in rows)
            assert any(a["actor"]==actor and a["hp"]>55 for r in rows for a in r.get("actors",[]))
    return result


def verify(args):
    root, lab = args.root, args.runs
    frozen = root/"frozen"
    subprocess.run([sys.executable,"-B",HERE.parent/"p8/freeze.py","verify","--out",frozen],check=True)
    seal = doc(frozen/"seal.json")
    exe = seal["files"]["windows/pal4-windows-vulkan.exe"]["sha256"]
    compat = doc(frozen/"author/compatibility.json")
    assert compat["complete"] and not compat["failed"] and not compat["changed"]
    parity = doc(args.parity)
    dashboard = {"seal":digest(frozen/"seal.json"),"exe":exe,"cases":{},"rejected":{}}
    for name, count in CASES.items():
        profile = root/"roster"/name
        lock = doc(profile/"apply.json")["lockSha256"]
        if name != "noInput": assert parity["roster/"+name] == lock, name
        else: assert lock == dashboard["cases"]["nativeDemo"]["lock"]
        dashboard["cases"][name] = game(lab/"roster"/name,name,count,exe,lock)
        print(name,"OK")
    for name in BAD:
        package = root/"roster"/name
        error = doc(package/"result.json")["error"]
        assert error == parity["roster/"+name] and error["code"] == "formation.invalid"
        assert error["package"] == "probe.lineup" and error["field"] == "combat/formation"
        assert doc(package/"profile.lock") == doc(root/"roster/classic/profile.lock")
        dashboard["rejected"][name] = error["message"]
    for name in ("five","six"):
        assert parity["touch/"+name]["points"]
    android = args.instrument.read_text("utf8")
    assert "PASS wardrobe signed disabled grant snapshot revoke" in android
    assert "five six invalid retained" in android and "INSTRUMENTATION_CODE: -1" in android
    post = lab/"post"
    stock = doc(post/"stock1/proof.json")
    assert stock["frame"] == 45 and stock["pixels"] == 0
    assert set(doc(post/"dress1/receipt.json")) == {"before","preview","restored"}
    flight = " ".join(doc(post/"control/events.json"))
    for event in ("hit=","reached position=","takeoff","submitted","landed position=","release reason=landed"):
        assert event in flight
    for folder, amount in [("caravan",113),("caravanSlots/save1",40),("caravanSlots/save2",50)]:
        assert sum(r["amount"] for r in doc(post/folder/"receipts.json")["charges"].values()) == amount
    for folder in ("media","gallery"):
        assert doc(post/folder/"receipt.json")["command"]
    for case,prefix in (("media","PASS M01"),("gallery","PASS existing Movie"),("ward","PASS live"),
                        ("control","ground ray"),("party","PASS real private"),("slots","PASS independent")):
        assert prefix in (root/(case+"Final.log")).read_text("utf8")
    args.out.write_text(json.dumps(dashboard,ensure_ascii=False,indent=2),encoding="utf8")
    print("PASS",len(CASES),"replays and",len(BAD),"negative profiles")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("root","runs","instrument","parity","out"):
        parser.add_argument("--"+option,type=Path,required=True)
    verify(parser.parse_args())
