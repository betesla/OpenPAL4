"""Run each converted ruleset through the real M01 field encounter, sequentially.

A failed or interrupted case remains evidence. A new run must use a new output
directory. Both drivers check the same seal; Android results additionally have
to match the corresponding desktop evidence, not just the expected HP.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
import sys

from compare_battle import inspect, read, require

MODS = Path(__file__).resolve().parents[2]


def sha(path):
    with path.open("rb") as f:
        return sha256(f.read()).hexdigest()


def addon_source(profiles, entries, tables, name):
    """No new monster table: use exactly the same signed parent and save branch."""
    require(name in entries and name not in tables and re.fullmatch(r"[a-z][a-z0-9_.-]*", name),
            "expected an add-on without its own monster table")
    profile = profiles / name
    enabled = read(profile / "profile.json")["enabled"]
    require(len(enabled)==2 and enabled[0] in tables and enabled[1]==name, "expected one parent and one add-on")
    parent = enabled[0]
    original = read(profiles / parent / "profile.lock")
    current = read(profile / "profile.lock")
    require(original.get("saveBranch") and original["saveBranch"]==current["saveBranch"],
            "add-on moved parent progress")
    require(original["order"]==[original["base"], parent] and current["order"]==original["order"]+[name]
            and all(current["packages"][k]==v for k,v in original["packages"].items()),
            "changed parent or unrelated provider")
    require(name in current["resources"].values(), "add-on owns no active resources")
    for key in enabled:
        require(sha(profile / "library" / (key+".p4mod"))==entries[key]["digest"]==current["packages"][key]["digest"],
                "changed dependency: "+key)
    return dict(tables[parent], addonParent=parent)


def jobs(a, *, include_parents=False):
    actual = read(a.dist / "index.json")
    expected = {}
    for folder in a.projects:
        for row in read(folder / "sources.json")["entries"]:
            if not row.get("monster2501"):
                continue
            name = row["id"]
            require(re.fullmatch(r"[a-z][a-z0-9_.-]*", name), "invalid suite name")
            if name in expected:
                require("assetSource" in row and row["monster2501"] == expected[name],
                        "ambiguous suite: " + name)
            source = actual["entries"][name]["origin"]
            require(all(source[k] == row[k] for k in ("author", "version", "sha256")), "different source " + name)
            expected[name] = row["monster2501"]
    require(expected, "no source data")
    require(read(a.profiles / "receipt.json")["catalog"] == sha(a.dist / "index.json"), "different package index")
    addons = getattr(a,"addon",None) or []
    selected = a.only or (sorted(expected)+addons if include_parents or not addons else addons)
    for addon in addons:
        expected[addon] = addon_source(a.profiles, actual["entries"], expected, addon)
    require(set(selected) <= set(expected) and len(selected) == len(set(selected)), "unknown or duplicate selection")
    for name in selected:
        if name in addons:
            yield name, expected[name]
            continue
        profile = a.profiles / name
        require(read(profile / "profile.json")["enabled"] == [name], "expected one active ruleset")
        require(read(profile / "profile.lock").get("saveBranch"), "missing private branch")
        require(sha(profile / "library" / (name + ".p4mod")) == actual["entries"][name]["digest"], "archive replaced")
        yield name, expected[name]


def observed_defeat(logs):
    # The final observation can be interrupted when the automation exits.
    # Only count a loss with a completed result AND a native state transition.
    runtime = logs / "runtime.log"
    trace = logs / "combat-inputs.jsonl"
    if not runtime.is_file() or not trace.is_file():
        return False
    report = runtime.read_text("utf8", errors="replace")
    if "PALIV_COMBAT -> PALIV_GAME_OVER" not in report:
        return False
    results = []
    for line in trace.read_bytes().splitlines():
        try:
            row = json.loads(line)
        except (UnicodeError, ValueError):
            continue
        if row.get("event") == "end_sequence":
            results.append(row.get("result"))
    return results == [0]


def run(a, name, source):
    profile = a.profiles / name
    out = a.out / name
    python = [sys.executable, "-B"]
    args = ["--combat-seed", str(a.combat_seed), "--slot", a.slot, "--data", a.data, "--seal", a.seal]
    if a.trace_only:
        args.append("--trace-only")
    if a.opening_stunt:
        args.extend(["--opening-stunt", *map(str,a.opening_stunt)])
        if a.stunt_casts>1:args.extend(["--stunt-casts",str(a.stunt_casts)])
    if a.attack_pointer:
        args.append("--attack-pointer")
    if a.android:
        command = [*python, MODS / "ports/android_game/replay.py", *args, "--route", "--restart-lab",
                   "--adb", a.adb, "--serial", a.serial, "--avd", a.avd, "--instrument-apk", a.instrument_apk,
                   "--ui", a.ui, "--duration", a.duration, "--fixture", profile, "--output", out]
    else:
        command = [*python, MODS / "ports/p10/replay.py", *args, "--exe", a.exe, "--profile", profile,
                   "--out", out, "--frames", "0"]
        if a.normal_clock:
            command.append("--normal-clock")
    log = a.out / (name + ".txt")
    with log.open("xb") as output:
        proc = subprocess.run(list(map(str, command)), stdout=output, stderr=subprocess.STDOUT)
    if proc.returncode:
        logs = out if a.android else out / "logs"
        for file in ("runtime.log", "combat-inputs.jsonl"):
            if (logs / file).exists():
                for line in (logs / file).read_text("utf8", errors="replace").splitlines():
                    if any(key in line for key in ("first_runtime_failure=", "runtime_exception", "fatal=")):
                        raise ValueError(line[:400])
        if observed_defeat(logs):
            raise ValueError("game over (result 0); victory and scene return not verified")
        raise ValueError(log.read_text("utf8", errors="replace").strip().splitlines()[-1][:400] if log.stat().st_size else "no trace")
    actual = inspect(out, profile, a.android)
    require(actual["source"] == sha(a.slot), "wrong initial save")
    require(actual["enemies"] == [[2501, source["CA_MAX_HP"]]] * 2, "native HP differs from source table")
    if a.android:
        require(actual == inspect(a.desktop / name, profile, False), "combat state differs from desktop")
    return actual


def main(a):
    require(a.opening_stunt or a.stunt_casts==1,"cast count requires opening stunt")
    if a.opening_stunt:
        require(not a.attack_pointer and all(0<n<=65535 for n in a.opening_stunt),"invalid opening strategy")
    selected = list(jobs(a))
    seal = sha(a.seal / "seal.json")
    if a.android:
        require(all([a.desktop, a.adb, a.serial, a.avd, a.instrument_apk, a.ui]), "missing emulator inputs")
        pc = read(a.desktop / "run.json")
        require(pc.get("traceOnly", False) == a.trace_only, "different trace mode")
        require(pc.get("openingStunt")==a.opening_stunt and pc.get("stuntCasts",1)==a.stunt_casts,
                "different opening stunt or count")
        require(pc.get("attackPointer",False) == a.attack_pointer,"different attack strategy")
        require(pc.get("combatSeed", 1) == a.combat_seed, "desktop battle seed differs")
        require(pc["seal"] == seal and pc["platform"] == "windows", "different desktop build")
    else:
        require(a.exe, "missing desktop player")
    require(not a.out.resolve().is_relative_to(MODS.parents[1]), "evidence must be outside the checkout")
    a.out.mkdir(exist_ok=False, parents=True)
    metadata = dict(attackPointer=a.attack_pointer, seal=seal, combatSeed=a.combat_seed, platform="android" if a.android else "windows", slot=sha(a.slot),
                    suites=[n for n, _ in selected])
    if a.trace_only:metadata["traceOnly"]=True
    if a.opening_stunt:metadata["openingStunt"]=a.opening_stunt
    if a.stunt_casts>1:metadata["stuntCasts"]=a.stunt_casts
    (a.out / "run.json").write_text(json.dumps(metadata, indent=2), "utf8")
    failed = 0
    with (a.out / "results.jsonl").open("x", encoding="utf8") as f:
        for name, source in selected:
            record = dict(id=name, source=source)
            try:
                record["actual"] = run(a, name, source)
                print(name, "OK", flush=True)
            except (ValueError, OSError, KeyError, StopIteration, subprocess.SubprocessError) as e:
                failed += 1
                record["failure"] = str(e) or type(e).__name__
                record["outcome"] = "defeat" if record["failure"].startswith("game over (result 0)") else "error"
                print(name, record["failure"], flush=True)
            f.write(json.dumps(record, ensure_ascii=False) + "\n")
            f.flush()
    print(len(selected) - failed, "of", len(selected), "passed")
    return int(bool(failed))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("profiles", "dist", "data", "slot", "seal", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--projects", type=Path, nargs="+", required=True)
    parser.add_argument("--only", nargs="+")
    parser.add_argument("--addon", action="append", help="verify an add-on on its signed parent profile")
    parser.add_argument("--combat-seed", type=int, default=1)
    parser.add_argument("--opening-stunt",nargs=2,type=int,metavar=("ACTOR","RECORD"))
    parser.add_argument("--stunt-casts",type=int,choices=range(1,9),default=1)
    parser.add_argument("--attack-pointer",action="store_true")
    parser.add_argument("--trace-only", action="store_true", help="keep the event trace, not per-action BMPs")
    parser.add_argument("--normal-clock", action="store_true")
    parser.add_argument("--android", action="store_true")
    for key in ("desktop", "exe", "adb", "ui", "instrument-apk"):
        parser.add_argument("--" + key, type=Path)
    parser.add_argument("--serial")
    parser.add_argument("--avd")
    parser.add_argument("--duration", type=int, default=280)
    sys.exit(main(parser.parse_args()))
