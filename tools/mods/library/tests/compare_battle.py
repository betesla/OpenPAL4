"""Compare two real SDL/Vulkan M01 runs; setup or a CLI plan is never a pass."""
from pathlib import Path
from hashlib import sha256
import argparse
import json
import re


def require(condition, msg):
    if not condition:
        raise ValueError(msg)


def read(file):
    return json.loads(file.read_bytes())


def events(file):
    return [json.loads(line) for line in file.read_bytes().splitlines() if line.strip()]


def inspect(folder, profile, android):
    logs = folder if android else folder/"logs"
    lock = read(profile/"profile.lock")
    expected = sha256((profile/"profile.lock").read_bytes()).hexdigest()
    receipt = read(folder/"receipt.json")
    require(read(profile/"profile.json") == (read(folder/"profile.json") if android else receipt["profile"]),
            "profile does not match")
    if android:
        require(receipt["route"] and receipt["sourceSlotSha256"] == receipt["deviceSlotAfterSha256"],
                "not a private replay, or input slot changed")
        session = read(folder/"last-session.json")
        require(session["status"]==("mounted" if read(profile/"profile.json")["enabled"] else "disabled"),
                "unexpected Android session status")
        status=read(folder/"status.json")
        require(status["started"] and status["version"]=="android-vulkan" and status["gl_error"]==0,
                "Android player was not healthy")
        require(session["lockSha256"] == receipt["lockSha256"] == expected and
                session["packages"] == lock["packages"] and read(folder/"live-lock.json")==lock,
                "Android plan/player mismatch")
        source = receipt["sourceSlotSha256"]
    else:
        opened = [r["lock"] for r in events(folder/"hits.jsonl") if r.get("event")=="open"]
        require(opened and set(opened)=={expected}, "PC player did not activate this exact lock")
        require("desktop=3840x2160" in receipt["display"], "wrong desktop test display")
        source = receipt["source"]
    if "saveBranch" in lock and "saveRouter" not in lock:
        require(receipt.get("branchSource")==source, "private branch input was not verified")
    runtime = (logs/"runtime.log").read_text(encoding="utf8",errors="replace")
    require(not any(s in runtime for s in ["fatal=", "first_runtime_failure=", "mods disabled", "SAVE_LAYER_SUSPENDED",
                                           "party sync rejected", "world.spawn error=", "battle.framework rollback"]),
            "player reported errors or battle framework rollback")
    require("M01/1" in runtime and "renderer=" in runtime, "actual field and renderer required")
    seed = receipt.get("combatSeed", 1)
    require(f"combat skill seed={seed} " in runtime, "battle not using expected private seed")
    rows = events(logs/"combat-inputs.jsonl")
    require(not any(r.get("observation")=="runtime_exception" for r in rows),"runtime exception")
    before, = [r for r in rows if r.get("event")=="scene_before_combat"]
    after, = [r for r in rows if r.get("event")=="scene_after_combat"]
    end, = [r["result"] for r in rows if r.get("event")=="end_sequence"]
    require(end == 1 and any(r.get("observation")=="scene_return" for r in rows), "expected one victory and scene return")
    actors = next(r["actors"] for r in rows if r.get("actors"))
    enemies = [[r["record_id"], r["hp"]] for r in actors if not r["player"]]
    rates = re.findall(r"combat.rate applied factor=([0-9.]+)",runtime)
    return dict(lock=expected, source=source, combatSeed=seed, before=before, after=after, enemies=enemies,
                rates=[float(x) for x in rates], victory=end)


def classic_deaths(reference, pc, android):
    """P10 predates typed death receipts. Add the two exact M01 events to it.

    Do not filter any current rows. Desktop uses the original frame numbers;
    Android advances at its own cadence and must observe the same deaths.
    """
    require(len(reference) == 53, "not the P10 classic recording")
    expected = []
    receipts = []
    for row in reference:
        expected.append(row)
        if row.get("frame") not in (128, 169):
            continue
        actor = {128: 1, 169: 2}[row["frame"]]
        receipts.append(dict(event="native_death", sequence=actor, actor=actor, player=0, accepted=1,
                             marker=0, markerAfter=0, stateBefore=3, stateAfter=3, hpBefore=0,
                             hpAfter=0, hpBasis=0, cap=0, written=0, notified=0, eventHp=0,
                             consumeSkill=0, ownedBefore=0, ownedAfter=0))
        expected.append(receipts[-1])
    require(len(receipts) == 2 and expected == pc, "stock transcript or death notification changed")
    for rows in (pc, android):
        indices = [n for n, row in enumerate(rows) if row.get("event") == "native_death"]
        require([rows[n] for n in indices] == receipts, "different classic deaths")
        for n in indices:
            require(0 < n < len(rows) - 1, "unbracketed death")
            for snapshot in (rows[n-1], rows[n+1]):
                actor, = [a for a in snapshot.get("actors", []) if a["actor"] == rows[n]["actor"]]
                require(not actor["player"] and actor["hp"] == 0 and actor["facet_state"] == 3,
                        "death event outside the original monster state")


def compare(a):
    pc = inspect(a.pc,a.profile,False)
    device = inspect(a.android,a.profile,True)
    require(pc==device, f"observations differ: {pc} versus {device}")
    if a.hp is not None:
        require(pc["enemies"]==[[2501,a.hp]]*2, "wrong native monster health")
    if a.rate is not None:
        require(set(pc["rates"])=={a.rate},"combat clock did not take effect")
    if a.guaranteed_drops:
        items = dict(pc["before"]["items"])
        for key in (3000,3035,3175):
            items[key] += 2
        require(items==dict(pc["after"]["items"]),"expected the three configured item slots per monster")
    if writer := getattr(a, "revival_writer", None):
        from revive_receipts import timed_revival
        require(writer > 0, "expected a timed skill record")
        pc["timedRevival"] = timed_revival(events(a.pc/"logs/combat-inputs.jsonl"), writer)
        require(pc["timedRevival"] == timed_revival(events(a.android/"combat-inputs.jsonl"), writer),
                "different native reactivation")
    typed = getattr(a, "classic_death_receipts", False)
    require(not typed or a.reference, "--classic-death-receipts requires the P10 --reference")
    if a.reference:
        ref = events(a.reference)
        now = events(a.pc/"logs/combat-inputs.jsonl")
        if typed:
            require(sha256(a.reference.read_bytes()).hexdigest() ==
                    "9073be088554b2ac844f11b46f62a6de565a250afb4d2757f6161cfc5ef5ea4e",
                    "different P10 reference")
            classic_deaths(ref, now, events(a.android/"combat-inputs.jsonl"))
        else:
            require(ref==now,"stock event transcript changed")
    print(json.dumps(pc,ensure_ascii=False))


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ("pc","android","profile"):
        parser.add_argument("--"+arg,required=True,type=Path)
    parser.add_argument("--reference",type=Path)
    parser.add_argument("--classic-death-receipts", action="store_true",
                        help="Require the P10 stock transcript plus two exact G13+ death receipts")
    parser.add_argument("--revival-writer",type=int,
                        help="Require a full M01 revival, later living turn, ordinary death and victory")
    parser.add_argument("--hp",type=int)
    parser.add_argument("--rate",type=float)
    parser.add_argument("--guaranteed-drops",action="store_true")
    compare(parser.parse_args())
