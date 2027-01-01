"""Correlate actual VM commits, normal-attack settlement and a new VK presentation."""
import math
from pathlib import Path
import re
import time

from PIL import Image, ImageChops

from player import require
from live import records
from project import sha


def now_us():
    return time.time_ns() // 1000


def snapshot(player, state, path):
    name = "frame-%d.bmp" % state["frame"]
    source = player.root / name
    require(state["capture"] == name and source.is_file(), "capture.stale", "No capture of this frame")
    with Image.open(source) as bmp:
        rgb = bmp.convert("RGB")
        require(rgb.getbbox() is not None, "capture.empty", "Empty VK framebuffer")
        rgb.save(path, compress_level=1)
    return dict(path=str(path), sha256=sha(path.read_bytes()), width=rgb.width, height=rgb.height)


def verify_image(info):
    path = Path(info["path"])
    require(path.is_file() and sha(path.read_bytes()) == info["sha256"], "capture.changed", str(path))
    with Image.open(path) as image:
        return image.convert("RGB")


def settlement(root, run_id, hits):
    inputs = records(root / "logs/combat-inputs.jsonl")
    battle = next((b for b in inputs if b.get("combat_request_assigned") and b.get("combat_seed") == 1
                   and b.get("world") == "M01" and b.get("actors")), None)
    require(battle, "event.input", "Not the seeded M01 encounter")
    actors = {a["actor"]: a["record_id"] for a in battle["actors"]}
    text = (root / "stderr.log").read_text("utf-8", errors="replace")
    marker = "vk-dev run=" + run_id + "\n"
    require(text.count(marker) == 1, "event.stale", "Missing unique run marker")
    lines = text.split(marker)[1].splitlines()
    draws, settled, damage = [], [], None
    for line in lines:
        if line.startswith("normal-attack rng "):
            draws.append({k:int(v) for k,v in re.findall(r"(\w+)=(\d+)", line)})
        elif line.startswith("normal-attack damage "):
            damage = dict(re.findall(r"(\w+)=(\S+)", line))
        elif line.startswith("s2-settle ") and damage and damage["kind"] == "0":
            hp = {k:int(v) for k,v in re.findall(r"(\w+)=(-?\d+)", line)}
            hit = hits[len(settled)]
            require(all(int(damage[k]) == hp[k] and hp[k] in actors for k in ("source","target")),
                    "event.actor", "Actor or target changed")
            require(all(math.isclose(float(damage[k]), hit["damage"][k], rel_tol=1e-5)
                        for k in ("main", "secondary")), "event.damage", "VM and engine disagree")
            require(hp["hp_after"] == max(0, hp["hp_before"] + int(hit["damage"]["main"])),
                    "event.hp", "Unexpected HP settlement")
            require(draws and all(d["source"] == hp["source"] and d["target"] == hp["target"] for d in draws),
                    "event.random", "Missing or unrelated RNG stream")
            settled.append(dict(**hp, reflection=hp["attacker_before"] - hp["attacker_after"],
                                sourceRole=actors[hp["source"]], targetRole=actors[hp["target"]], rng=draws))
            draws, damage = [], None
            if len(settled) == len(hits):
                return settled
    require(False, "event.missing", "Expected physical settlement did not occur")


def collect(player, receipt, start, active, cp, run_id, count, public_generation, start_us):
    require(receipt["runId"] == run_id and receipt["generation"] == start["generation"]
            and receipt["paused"] and not receipt["pinned"] and receipt["hits"] == count
            and receipt["frame"] > start["frame"] and receipt["eventUs"] >= start_us
            and receipt["scene"]["state"] == 3, "event.stale", "Not a fresh combat frame")
    player.verify_inputs()
    rows = [r for r in records(player.root / "hits.jsonl") if r.get("runId") == run_id]
    require([r["event"] for r in rows] == ["beginReplay"] + ["hit","commit"] * count
            and all(r["generation"] == receipt["generation"] for r in rows), "event.sequence",
            "Missing, duplicated, interrupted or mixed-generation actions")
    hits = rows[1::2]
    require(all(hit["action"] == commit["action"] == i and hit["lock"] == active["digest"]
                and start_us <= hit["hitUs"] <= receipt["eventUs"]
                for i, (hit, commit) in enumerate(zip(hits, rows[2::2]), 1)),
            "event.lock", "Action, lock or timestamp mismatch")
    settled = settlement(player.root, run_id, hits)
    directory = player.session / "runs" / run_id
    directory.mkdir(parents=True)
    image = snapshot(player, receipt, directory / "combat.png")
    for hit, actual in zip(hits, settled):
        hit["settlement"] = actual
    info = dict(runId=run_id, checkpointId=cp["checkpointId"], event=f"combat.physical:{count}",
                processEpoch=player.epoch, pid=player.process.pid, generation=public_generation,
                nativeGeneration=receipt["generation"], revision=active["revision"], lock=active["digest"],
                frame=receipt["frame"], sceneFrame=receipt["sceneFrame"], scene=receipt["scene"],
                sceneSerial=receipt["sceneSerial"], engineRestarted=False,
                sceneRebuilt=receipt["sceneSerial"] != start["sceneSerial"],
                screenshot=image, hits=hits, display=player.check_display(), inputs=player.inputs,
                startUs=start_us, eventUs=receipt["eventUs"])
    return info


def summary(info):
    return {**{k:v for k,v in info.items() if k not in ("hits","functions")},
            "impact": info["hits"][-1]}


def compare(before, after, directory):
    first, last = before["hits"][-1], after["hits"][-1]
    require(before["runId"] != after["runId"] and before["eventUs"] < after["eventUs"] and
            (before["processEpoch"] != after["processEpoch"] or before["frame"] < after["frame"]),
            "diff.stale", "Need two different, ordered executions")
    require(all(before[k] == after[k] for k in ("checkpointId","event","scene","inputs"))
            and len(before["hits"]) == len(after["hits"]), "diff.scene", "Different checkpoint, scene or event")
    for l, r in zip(before["hits"], after["hits"]):
        require(l["input"] == r["input"] and all(l["settlement"][k] == r["settlement"][k]
                for k in ("rng","source","target","sourceRole","targetRole")), "diff.input",
                "Action recipients, physical inputs or random samples diverged")
    left, right = [verify_image(r["screenshot"]) for r in (before, after)]
    require(left.size == right.size, "diff.extent", "Presentation sizes differ")
    delta = ImageChops.difference(left, right)
    path = directory / (before["runId"] + "-" + after["runId"] + ".png")
    delta.save(path)
    def pair(a,b):
        return {"before":a, "after":b, "delta":b-a}
    return dict(before=before["runId"], after=after["runId"], event=after["event"],
                sameInputs=True, sameRandom=True, generations=[before["generation"], after["generation"]],
                damage={k:pair(first["damage"][k], last["damage"][k]) for k in ("main","secondary")},
                settlement={k:pair(first["settlement"][k], last["settlement"][k])
                            for k in ("hp_before","hp_after","attacker_before","attacker_after","reflection")},
                traces=[first["trace"], last["trace"]], pixels=dict(path=str(path), bounds=delta.getbbox()),
                screenshots=[before["screenshot"], after["screenshot"]])
