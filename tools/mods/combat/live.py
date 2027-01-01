"""Isolated Windows VK M01 replay. Never writes the supplied save or MOD root."""
import argparse
import ctypes
from ctypes import wintypes
import json
import math
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import time

from verify import check, trace


class POINTL(ctypes.Structure):
    _fields_ = [("x", wintypes.LONG), ("y", wintypes.LONG)]


class DEVMODEW(ctypes.Structure):
    _fields_ = [("device", wintypes.WCHAR * 32), ("spec", wintypes.WORD),
                ("driver", wintypes.WORD), ("size", wintypes.WORD), ("extra", wintypes.WORD),
                ("fields", wintypes.DWORD), ("position", POINTL), ("orientation", wintypes.DWORD),
                ("fixed", wintypes.DWORD), ("color", wintypes.SHORT), ("duplex", wintypes.SHORT),
                ("yresolution", wintypes.SHORT), ("ttoption", wintypes.SHORT),
                ("collate", wintypes.SHORT), ("form", wintypes.WCHAR * 32),
                ("logpixels", wintypes.WORD), ("bits", wintypes.DWORD), ("width", wintypes.DWORD),
                ("height", wintypes.DWORD), ("flags", wintypes.DWORD), ("frequency", wintypes.DWORD),
                ("icmmethod", wintypes.DWORD), ("icmintent", wintypes.DWORD),
                ("mediatype", wintypes.DWORD), ("dithertype", wintypes.DWORD),
                ("reserved1", wintypes.DWORD), ("reserved2", wintypes.DWORD),
                ("panningwidth", wintypes.DWORD), ("panningheight", wintypes.DWORD)]


class DISPLAY_DEVICEW(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("name", wintypes.WCHAR * 32),
                ("description", wintypes.WCHAR * 128), ("flags", wintypes.DWORD),
                ("identifier", wintypes.WCHAR * 128), ("key", wintypes.WCHAR * 128)]


def displays():
    if sys.platform != "win32":
        raise RuntimeError("this replay requires Windows")
    user = ctypes.windll.user32
    found = []
    for i in range(64):
        device = DISPLAY_DEVICEW(); device.cb = ctypes.sizeof(device)
        if not user.EnumDisplayDevicesW(None, i, ctypes.byref(device), 0):
            break
        if not device.flags & 1:  # DISPLAY_DEVICE_ATTACHED_TO_DESKTOP
            continue
        mode = DEVMODEW(); mode.size = ctypes.sizeof(mode)
        if user.EnumDisplaySettingsW(device.name, -1, ctypes.byref(mode)):
            found.append({"name": device.name, "description": device.description,
                          "width": mode.width, "height": mode.height,
                          "x": mode.position.x, "y": mode.position.y})
    if not any(d["width"] == 3840 and d["height"] == 2160 for d in found):
        raise RuntimeError("no currently active 3840x2160 display")
    return found


def records(path):
    if not path.exists():
        return []
    data = path.read_bytes()
    rows = []
    # Ignore an in-progress final write until its newline appears.
    for line in data.split(b"\n")[:-1]:
        rows.append(json.loads(line))
    return rows


def evidence(output, rows, hot, story, compare):
    runtime = (output / "logs/runtime.log").read_text("utf-8", errors="replace")
    display = next((s for s in runtime.splitlines() if s.startswith("test_display ")), "")
    check("desktop=3840x2160" in display and "saved_display_restore=skipped" in display, display)
    check("combat skill seed=1 " in runtime, "missing combat seed")
    check(sum(row["event"] == "open" for row in rows) == 1, "expected one battle session")
    hits = trace(rows, hot, story)
    logs = records(output / "logs/combat-inputs.jsonl")
    active = next((r for r in logs if r.get("combat_request_assigned") and r.get("combat_seed") == 1
                   and r.get("world") == "M01" and r.get("actors")), None)
    check(active is not None, "missing M01 combat inputs")
    actors = {str(a["actor"]): a["record_id"] for a in active["actors"]}
    check((2579 if story else 2501) in actors.values(), actors)
    if story:
        check("game call 92 story 10602 i:2579" in runtime, "wrong scripted request")
    rng, settled = [], []
    damage = None
    for line in (output / "stderr.log").read_text("utf-8", errors="replace").splitlines():
        if line.startswith("normal-attack rng "):
            rng.append(line)
        elif line.startswith("normal-attack damage "):
            damage = dict(re.findall(r"(\w+)=(\S+)", line))
        elif line.startswith("s2-settle ") and damage:
            if damage["kind"] == "0":
                hp = {k:int(v) for k,v in re.findall(r"(\w+)=(-?\d+)", line)}
                check(all(int(damage[k]) == hp[k] and damage[k] in actors for k in ("source","target")), line)
                hit = hits[len(settled)]
                value = hit["damage"]["main"]
                check(math.isclose(value,float(damage["main"]),rel_tol=1e-5), "settlement formula mismatch")
                check(hp["hp_after"] == max(0,hp["hp_before"]+int(value)), line)
                settled.append(hp)
                if len(settled) == 3:
                    break
            damage = None
    check(len(settled) == 3 and rng, "settlement or random transcript incomplete")
    result = dict(display=display, actors=actors, hits=hits, settled=settled, rng=rng)
    if not story:
        check(any(r.get("event") == "end_sequence" and r["result"] == 1 for r in logs) and
              any(r.get("observation") == "scene_return" for r in logs), "missing victory or scene return")
        health = {r["event"]: next(a["hp"] for a in r["players"] if a["role"] == 1001)
                  for r in logs if r.get("event") in ("scene_before_combat", "battle_final_players", "scene_after_combat")}
        check(actors[str(settled[1]["target"])] == 1001 and
              health["scene_before_combat"] == settled[1]["hp_before"] and
              health["battle_final_players"] == health["scene_after_combat"] == settled[1]["hp_after"],
              "player HP differs across battle writeback")
        result["player_hp"] = health
    if compare:
        base = json.loads((compare / "receipt.json").read_bytes())
        check(hot and not base["hot"] and base["status"] == "verified" and base["actors"] == actors and
              base["story"] == story and base["rng"] == rng, "different encounter or RNG")
        for a, b in zip(base["hits"], hits, strict=True):
            check(a["input"] == b["input"] and a["damage"]["secondary"] == b["damage"]["secondary"],
                  "different formula input")
        check(base["settled"][0] == settled[0], "first action changed")
        for old, new in zip(base["settled"], settled, strict=True):
            check((old["source"], old["target"]) == (new["source"], new["target"]), "different target")
        if not story:
            check(any(a["hp_before"] == b["hp_before"] and a["hp_after"] > b["hp_after"]
                      for a,b in zip(base["settled"],settled)), "no observable HP difference")
        result["baseline"] = str(compare)
        result["baseline_hp"] = [case["hp_after"] for case in base["settled"]]
    return result


def stock_evidence(output, baseline):
    """No guest loaded: compare observed native samples, not invented service hits."""
    base = json.loads((baseline / "receipt.json").read_bytes())
    check(base["status"] == "verified" and not base["hot"] and not base["story"] and
          not base.get("stock"), "expected a verified stock-formula package replay")
    runtime = (output / "logs/runtime.log").read_text("utf8", errors="replace")
    display = next(line for line in runtime.splitlines() if line.startswith("test_display "))
    check("desktop=3840x2160" in display and "saved_display_restore=skipped" in display, display)
    check("combat skill seed=1 " in runtime, "combat seed")
    def actions(directory):
        lines = (directory / "stderr.log").read_text("utf8", errors="replace").splitlines()
        return [s for s in lines if s.startswith(("normal-attack rng ", "normal-attack damage ", "s2-settle "))]
    trace = actions(output)
    check(sum(line.startswith("s2-settle ") for line in trace) >= 3 and
          trace == actions(baseline), "native RNG, damage or settlement changed")
    rows = records(output / "logs/combat-inputs.jsonl")
    check(any(r.get("event") == "end_sequence" and r["result"] == 1 for r in rows) and
          any(r.get("observation") == "scene_return" for r in rows), "no victory/return")
    hp = {r["event"]:next(a["hp"] for a in r["players"] if a["role"] == 1001)
          for r in rows if r.get("event") in base["player_hp"]}
    check(hp == base["player_hp"], "stock player HP or writeback changed")
    return dict(stock=True, display=display, samples=len(trace), player_hp=hp, baseline=str(baseline))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("exe", "data", "slot", "root", "output"):
        p.add_argument("--" + name, type=Path, required=True)
    p.add_argument("--timeout", type=int, default=600)
    p.add_argument("--hot", action="store_true", help="inject the rejected and corrected requests")
    p.add_argument("--stock-vs", type=Path, help="omit MOD root, compare with a verified cold field battle")
    p.add_argument("--expect-missing", action="store_true", help="verify clean startup rejection of a removed base")
    p.add_argument("--compare", type=Path, help="compare a hot replay with a verified cold output directory")
    p.add_argument("--story", action="store_true", help="boss 2579 (full reduction), instead of field combat")
    args = p.parse_args()
    if args.stock_vs and (args.hot or args.story or args.compare or args.expect_missing):
        p.error("--stock-vs requires a separate field replay")
    if args.timeout <= 0 or args.timeout > 3600:
        p.error("timeout must be 1..3600 seconds")
    if args.expect_missing and (args.hot or args.compare or args.story):
        p.error("--expect-missing is a separate startup test")
    exe, data, slot, mod_root, output = (getattr(args, n).resolve() for n in ("exe", "data", "slot", "root", "output"))
    if not exe.is_file() or not slot.is_file() or not data.is_dir() or not mod_root.is_dir():
        p.error("exe, data, slot or MOD root does not exist")
    if output.exists() or any(output == base or base in output.parents for base in (data, slot.parent, mod_root)):
        p.error("output must be new and outside data, slot and MOD roots")
    display_list = displays()
    repo = Path(__file__).resolve().parents[3]
    route = repo / "game/tests/routes/vk_story_fixtures/opening_inputs.txt"
    points = (repo / "game/tests/routes/vk_story_fixtures/m01_cave_memory_near_waypoints.txt"
              if args.story else Path(__file__).with_name("m01-field.txt"))
    if not route.is_file() or not points.is_file():
        p.error("M01 route fixtures missing")
    output.mkdir(parents=True)
    private = output / "private"; (private / "save").mkdir(parents=True)
    shutil.copyfile(slot, private / "save/0.dat")
    logs = output / "logs"; logs.mkdir()
    hit_log = output / "hits.jsonl"
    env = {k: v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_", "VK_", "SDL_"))}
    env["__COMPAT_LAYER"] = "HIGHDPIAWARE"
    if args.hot:
        env["PAL4_MOD_STEPS"] = str(mod_root / "steps.json")
    env.update(PAL4_TEST_DISPLAY="1", PAL4_MOD_ROOT=str(mod_root), PAL4_MOD_LOG=str(hit_log),
               PAL4_TRACE_NORMAL_ATTACK="1")
    if args.stock_vs:
        del env["PAL4_MOD_ROOT"]
    # Direct VK player, not the distribution launcher's --play switch.
    command = [str(exe), "--hidden", "--data", str(data), "--logs", str(logs),
               "--test-game-seed", "1",
               "--save-root", str(private), "--load-slot", "0", "--route", str(route),
               "--route-waypoints", str(points), "--test-route-camera-relative", "--test-combat-inputs",
               "--test-combat-seed", "1",
               "--test-combat-normal", "--test-combat-input-interval", "3",
               "--audio-backend", "null", "--test-seconds", str(args.timeout)]
    if args.story:
        command.extend(["--test-position-scene", "M01/1", "--test-position", "440.653", "-65", "-780.273",
                        "--test-combat-policy", "m01-first", "--test-chapter-story",
                        "--test-story-speed-10x", "--test-combat-speed-10x"])
    receipt = {"displays": display_list, "command": command, "policy": "M01/1 10600",
               "story": args.story, "hot": args.hot}
    start = time.monotonic()
    with (output / "stdout.log").open("wb") as out, (output / "stderr.log").open("wb") as err:
        process = subprocess.Popen(command, cwd=repo, env=env, stdout=out, stderr=err)
        status = "timeout"
        try:
            while time.monotonic() - start < args.timeout:
                rows = records(hit_log)
                complete = sum(r["event"] == "hit" for r in rows) >= 3 and rows[-1]["event"] == "commit"
                # The field driver exits after the victory/writeback; the
                # chapter driver continues into another battle and is bounded.
                if complete and args.story:
                    status = "three_hits_observed"
                    break
                if process.poll() is not None:
                    status = "three_hits_observed" if complete and not process.returncode else "player_failed"
                    if args.stock_vs and not process.returncode and not rows:
                        status = "stock_return"
                    break
                time.sleep(0.1)
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill(); process.wait()
    receipt.update(status=status, returncode=process.returncode, elapsed_seconds=round(time.monotonic()-start, 3))
    if args.expect_missing:
        diagnostic = (output / "stderr.log").read_text("utf-8",errors="replace").strip()
        clean = (process.returncode == 1 and "package.missing: pal4.base" in diagnostic
                 and "secondary_combat_cleanup_failure" not in diagnostic and not records(hit_log))
        receipt.update(status="verified" if clean else "failed", diagnostic=diagnostic)
    elif status == "stock_return":
        try:
            receipt.update(stock_evidence(output, args.stock_vs))
            receipt["status"] = "verified"
        except (ValueError, KeyError, OSError, IndexError, StopIteration) as error:
            receipt.update(status="failed", reason=str(error))
    elif status == "three_hits_observed":
        try:
            receipt.update(evidence(output, records(hit_log), args.hot, args.story, args.compare))
            receipt["status"] = "verified"
        except (ValueError, KeyError, OSError, IndexError, StopIteration) as error:
            receipt.update(status="failed", reason=str(error))
    (output / "receipt.json").write_text(json.dumps(receipt, indent=2, ensure_ascii=False), encoding="utf-8")
    print(json.dumps({k: receipt.get(k) for k in ("status","reason","actors","player_hp","baseline_hp")}))
    return 0 if receipt["status"] == "verified" else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError) as error:
        print(str(error), file=sys.stderr)
        sys.exit(1)
