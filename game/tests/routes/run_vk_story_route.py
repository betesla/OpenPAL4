"""Run a PAL4 VK route with isolated saves and evidence for each completed step."""

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import time


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write_json(path, value):
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    temporary.replace(path)


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def finite_number(value):
    return type(value) in (int, float) and math.isfinite(value)


def matches_check(check, contents):
    pattern = re.compile(check["regex"])
    if "position" not in check:
        return pattern.search(contents) is not None
    position = check["position"]
    for match in pattern.finditer(contents):
        try:
            actual = tuple(float(match[axis]) for axis in "xyz")
        except (TypeError, ValueError):
            continue
        if all(map(math.isfinite, actual)) and any(
                all(abs(value - expected) <= position["tolerance"]
                    for value, expected in zip(actual, point))
                for point in position["points"]):
            return True
    return False


def validate(plan):
    steps = plan["steps"]
    catalog = plan["coverage"]
    checkpoint_only = plan.get("checkpoint_only", False)
    if not steps or not catalog:
        raise ValueError("route needs steps and a coverage inventory")
    if any(kind not in {"main", "side", "combat", "interaction", "ending"} for kind in catalog.values()):
        raise ValueError("unknown coverage type")
    if type(plan["seed"]) is not int or not 0 <= plan["seed"] <= 0xffffffff:
        raise ValueError("seed must be a 32-bit unsigned integer")
    prior = {}
    reserved = {"--data", "--logs", "--save-root", "--rmlui-data", "--load-slot", "--test-game-seed",
                "--test-combat-seed", "--test-export-slot", "--test-save-point-slot", "--start-new-game", "--self-test",
                "--test-combat-low-monster-hp", "--test-combat-restore-health", "--test-m01-dragon-grass"}
    for index, step in enumerate(steps):
        name = step["id"]
        if not re.fullmatch(r"[a-z0-9_-]{1,60}", name) or name in prior:
            raise ValueError(f"invalid or duplicate step ID: {name}")
        args = step["args"]
        if any(arg.split("=", 1)[0] in reserved for arg in args):
            raise ValueError(f"{name} overrides runner-owned arguments")
        new_game = "--test-title-new-game" in args
        if not index and not new_game and not checkpoint_only:
            raise ValueError("the first step must select New Game through the title interface")
        if checkpoint_only and new_game:
            raise ValueError(f"{name} is a New Game step in a checkpoint-only plan")
        if checkpoint_only and "after" not in step:
            if "--test-loaded-story" not in args:
                raise ValueError(f"{name} needs an expected story for its starting checkpoint")
        elif not new_game:
            predecessor = prior.get(step.get("after"))
            if not predecessor or not {"export_slot", "save_point_slot"}.intersection(predecessor):
                raise ValueError(f"{name} requires a preceding step with an exported save")
        elif "after" in step:
            raise ValueError("the New Game step cannot consume a save")
        if "export_slot" in step and "save_point_slot" in step:
            raise ValueError(f"choose one way to write the continuation for {name}")
        slot = step.get("export_slot", step.get("save_point_slot"))
        if slot is not None:
            if type(slot) is not int or not 0 <= slot < 100 or (index and slot == 0):
                raise ValueError(f"invalid export slot in {name}")
            if "export_slot" in step and "--test-stop-story" not in args:
                raise ValueError(f"{name} needs a stable story target for automatic export")
            if "save_point_slot" in step and new_game:
                raise ValueError("the existing SavePoint driver requires a loaded save")
        checks = step["expect"]
        if not checks:
            raise ValueError(f"{name} requires observable assertions")
        expected_exit = step.get("expected_exit_code", 0)
        if type(expected_exit) is not int or expected_exit not in (0, 5):
            raise ValueError(f"{name} has an invalid expected exit code")
        if expected_exit == 5:
            battle = any(c.get("file") == "logs/combat-inputs.jsonl" and
                         '"event":"end_sequence"' in c.get("regex", "") and
                         '"result":0' in c.get("regex", "") and
                         '"observation":"game_over"' in c.get("regex", "") for c in checks)
            game_over = any(c.get("file") == "logs/runtime.log" and
                            "PALIV_GAME_OVER" in c.get("regex", "") and
                            "field encounter monster=" in c.get("regex", "") for c in checks)
            if "--test-combat-inputs" not in args or not battle or not game_over:
                raise ValueError(f"{name} expected defeat needs battle result and GameOver assertions")
        for check in checks:
            if check["covers"] not in catalog:
                raise ValueError(f"{name} references unknown coverage ID {check['covers']}")
            pattern = re.compile(check["regex"])
            if "position" in check:
                position = check["position"]
                if not set("xyz").issubset(pattern.groupindex):
                    raise ValueError(f"{name} position assertion requires named x, y, z captures")
                if (not isinstance(position, dict) or
                        not finite_number(position.get("tolerance")) or position["tolerance"] <= 0 or
                        not isinstance(position.get("points"), list) or not position["points"] or
                        any(not isinstance(point, list) or len(point) != 3 or
                            not all(map(finite_number, point)) for point in position["points"])):
                    raise ValueError(f"{name} position assertion requires finite XYZ points and positive tolerance")
        prior[name] = step


def run_step(step, plan, output, inputs, predecessor, previous_output):
    root = output / step["id"]
    root.mkdir(exist_ok=True)
    index = 1
    while (attempt := root / f"attempt-{index:03d}").exists():
        index += 1
    attempt.mkdir()
    saves = attempt / "save"
    saves.mkdir()
    if inputs["config"]:
        shutil.copyfile(inputs["config"], attempt / "config.cfg")
    args = [inputs["exe"], "--hidden", "--data", inputs["data"], "--rmlui-data", inputs["ui"],
            "--save-root", str(attempt), "--logs", str(attempt / "logs"), "--width", "800", "--height", "600",
            "--test-game-seed", str(plan["seed"])]
    if predecessor:
        source = (previous_output / predecessor["save"]).resolve()
        if not source.is_relative_to(previous_output):
            raise ValueError("preceding step's save is outside its run directory")
        if digest(source) != predecessor["save_sha256"]:
            raise ValueError("the preceding step's save changed")
        # Preserve the actual save from the preceding run. Use slot zero only
        # as the input for this private process.
        shutil.copyfile(source, saves / "0.dat")
        if source.with_suffix(".png").is_file():
            shutil.copyfile(source.with_suffix(".png"), saves / "0.png")
        for filename in ("pal4.set", "pal4-port.set"):
            previous = source.parent.parent / filename
            if previous.is_file():
                shutil.copyfile(previous, attempt / filename)
        args += ["--load-slot", "0"]
    flags = step["args"]
    args += [arg.format_map(inputs["variables"]) for arg in flags]
    # Keep decoded movie audio off even if a route selects another backend.
    args += ["--audio-backend", "null"]
    if "--test-combat-inputs" in flags:
        args += ["--test-combat-seed", str(plan["seed"])]
    if "export_slot" in step:
        args += ["--test-export-slot", str(step["export_slot"])]
    if "save_point_slot" in step:
        args += ["--test-save-point-slot", str(step["save_point_slot"])]
    write_json(attempt / "argv.json", args)
    env = os.environ.copy()
    # The route runner always opens a hidden window; only visible --play
    # tests use the dedicated 4K screen policy.
    env.pop("PAL4_TEST_DISPLAY", None)
    env["SDL_AUDIODRIVER"] = "dummy"
    env["ALSOFT_DRIVERS"] = "null"
    env.pop("PAL4_TEST_CHECKPOINT_DIR", None)
    failures = []
    started = time.monotonic()
    with (attempt / "stdout.log").open("wb") as out, (attempt / "stderr.log").open("wb") as err:
        try:
            process = subprocess.run(args, cwd=attempt, env=env, stdout=out, stderr=err, check=False,
                                     timeout=step.get("timeout_seconds", 180))
            if process.returncode != step.get("expected_exit_code", 0):
                failures.append(f"VK player exited with code {process.returncode}")
        except subprocess.TimeoutExpired:
            failures.append("VK player timed out")
    seconds = round(time.monotonic() - started, 2)
    checks = step["expect"]
    checks = [*checks, {"file": "logs/runtime.log",
                        "regex": rf"test game seed after session initialization={plan['seed']}\b"}]
    if "--test-story-speed-10x" in flags:
        checks = [*checks, {"file": "logs/runtime.log", "regex": r"test story speed=10\b"}]
    if predecessor is None:
        checks = [*checks, {"file": "logs/runtime.log", "regex": "test title New Game activated via SDL"}]
    if "export_slot" in step:
        checks = [*checks, {"file": "logs/runtime.log",
                            "regex": rf"test export saved slot={step['export_slot']}\b"}]
    if "save_point_slot" in step:
        checks = [*checks, {"file": "logs/runtime.log",
                            "regex": rf"SavePoint saved slot={step['save_point_slot']}\b"}]
    observed = set()
    for check in checks:
        artifact = (attempt / check["file"]).resolve()
        if (not artifact.is_relative_to(attempt) or not artifact.is_file() or
                not matches_check(check, artifact.read_text(encoding="utf-8", errors="replace"))):
            position = f" within {check['position']}" if "position" in check else ""
            failures.append(f"assertion failed: {check['file']} matches {check['regex']}{position}")
        elif "covers" in check:
            observed.add(check["covers"])
    result = {"id": step["id"], "attempt": attempt.relative_to(output).as_posix(), "elapsed_seconds": seconds,
              "failures": failures, "observed": sorted(observed)}
    slot = step.get("export_slot", step.get("save_point_slot"))
    if slot is not None:
        save = saves / f"{slot}.dat"
        if not save.is_file() or not save.stat().st_size:
            failures.append("VK player did not export a continuation save")
        else:
            result.update(save=save.relative_to(output).as_posix(), save_sha256=digest(save))
    result["passed"] = not failures
    result["covered"] = result["observed"] if not failures else []
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plan", type=Path)
    parser.add_argument("output", type=Path)
    for option in ("exe", "data", "ui"):
        parser.add_argument(f"--{option}", type=Path, required=True)
    parser.add_argument("--config", type=Path)
    parser.add_argument("--var", nargs=2, action="append", default=[], metavar=("NAME", "PATH"))
    parser.add_argument("--resume", action="store_true")
    parser.add_argument("--through", metavar="STEP", help="execute only the requested prefix")
    parser.add_argument("--case", action="append", metavar="STEP", help="run selected cases and their prerequisites")
    parser.add_argument("--keep-going", action="store_true", help="run independent cases after a failure")
    parser.add_argument("--replay-step", action="append", metavar="STEP", help="retest a continuation from a prior run; repeat to batch")
    parser.add_argument("--from-run", type=Path, help="read a previous continuation without modifying it")
    parser.add_argument("--fixture-save", type=Path, help="use an external DAT for selected story-guarded cases")
    args = parser.parse_args()
    plan = read_json(args.plan)
    validate(plan)
    if bool(args.replay_step) != bool(args.from_run) or (args.replay_step and (args.resume or args.through or args.case)):
        parser.error("--replay-step and --from-run must be used together in a new output directory")
    if args.through and (args.keep_going or args.case):
        parser.error("--through cannot be combined with --keep-going or --case")
    if args.fixture_save and (not args.case or args.from_run or args.resume):
        parser.error("--fixture-save requires selected --case values in a new output directory")
    if plan.get("checkpoint_only", False) and not (args.fixture_save or args.replay_step):
        parser.error("this plan requires --fixture-save or --replay-step")
    steps = plan["steps"]
    if args.through and args.through not in {step["id"] for step in plan["steps"]}:
        parser.error("--through does not name a step in the plan")
    if args.case:
        by_id = {step["id"]: step for step in steps}
        if any(name not in by_id for name in args.case):
            parser.error("--case does not name a step in the plan")
        selected = set()
        for name in args.case:
            while name and name not in selected:
                selected.add(name)
                name = None if args.fixture_save else by_id[name].get("after")
        steps = [step for step in steps if step["id"] in selected]
    inputs = {key: str(getattr(args, key).resolve(strict=True)) for key in ("exe", "data", "ui")}
    inputs["config"] = str(args.config.resolve(strict=True)) if args.config else None
    variables = {name: args.plan.resolve().parent / value for name, value in plan.get("fixtures", {}).items()}
    variables.update({name: Path(value) for name, value in args.var})
    inputs["variables"] = {name: str(path.resolve(strict=True)) for name, path in variables.items()}
    inputs["exe_sha256"] = digest(Path(inputs["exe"]))
    inputs["config_sha256"] = digest(args.config) if args.config else None
    # Fingerprint route input files as well as the executable so a changed
    # replay does not inherit old coverage when resumed.
    inputs["route_files"] = {}
    for name, value in inputs["variables"].items():
        path = Path(value)
        files = [path] if path.is_file() else sorted(member for member in path.rglob("*") if member.is_file())
        inputs["route_files"][name] = {str(file.relative_to(path.parent)): digest(file) for file in files}
    output = args.output.resolve()
    previous_output = args.from_run.resolve(strict=True) if args.from_run else output
    replay_predecessors = {}
    if args.replay_step:
        requested = set(args.replay_step)
        steps = [step for step in steps if step["id"] in requested and "after" in step]
        if len(steps) != len(requested):
            parser.error("each replay step must name an existing continuation step")
        previous_steps = read_json(previous_output / "results.json")["steps"]
        for step in steps:
            predecessor = previous_steps.get(step["after"])
            if not predecessor or not predecessor["passed"] or "save" not in predecessor:
                parser.error(f"the previous run has no passed save for {step['id']}")
            replay_predecessors[step["id"]] = predecessor
        inputs["checkpoint_origin"] = {"run": str(previous_output), "steps": {
            name: step["save_sha256"] for name, step in replay_predecessors.items()}}
    if args.fixture_save:
        fixture = args.fixture_save.resolve(strict=True)
        if fixture.suffix.lower() != ".dat" or not fixture.is_file():
            parser.error("--fixture-save must be a DAT file")
        if any(("after" not in step and not plan.get("checkpoint_only", False)) or
               "--test-loaded-story" not in step["args"] for step in steps):
            parser.error("each selected case must be a continuation with a required loaded story node")
        previous_output = fixture.parent
        save_hash = digest(fixture)
        replay_predecessors = {step["id"]: {"save": fixture.name, "save_sha256": save_hash, "passed": True}
                               for step in steps}
        inputs["fixture_save"] = {"path": str(fixture), "sha256": save_hash}
    identity = {"plan": plan, "inputs": inputs}
    results = {}
    report = output / "results.json"
    if args.resume:
        if read_json(output / "plan.json") != identity:
            raise ValueError("route inputs changed; create a new run directory")
        if report.exists():
            results = read_json(report)["steps"]
    else:
        output.mkdir(parents=True)
        write_json(output / "plan.json", identity)

    def record():
        covered = {name for result in results.values() for name in result["covered"] if result["passed"]}
        missing = sorted(plan["coverage"].keys() - covered)
        origin = "fixture_save" if args.fixture_save else "checkpoint" if args.replay_step else "new_game"
        write_json(report, {"origin": origin,
                            "steps": results, "covered": sorted(covered), "missing": missing,
                            "reached_ending": any(plan["coverage"][name] == "ending" for name in covered)})
        return missing

    for step in steps:
        name = step["id"]
        if results.get(name, {}).get("passed"):
            if name == args.through:
                return 0
            continue
        try:
            predecessor = replay_predecessors.get(name) or results.get(step.get("after"))
            if "after" in step and (not predecessor or not predecessor["passed"]):
                results[name] = {"id": name, "passed": False, "covered": [], "skipped": True,
                                 "failures": [f"preceding step {step['after']} did not pass"]}
                record()
                print(f"{name}: SKIPPED (missing passed checkpoint)", flush=True)
                if not args.keep_going:
                    return 1
                continue
            results[name] = run_step(step, plan, output, inputs, predecessor, previous_output)
        except (OSError, KeyError, ValueError) as error:
            results[name] = {"id": name, "passed": False, "covered": [], "failures": [str(error)]}
        record()
        seconds = results[name].get("elapsed_seconds")
        timing = f" ({seconds:.2f}s)" if seconds is not None else ""
        print(f"{name}: {'PASS' if results[name]['passed'] else 'FAIL'}{timing}", flush=True)
        if not results[name]["passed"] and not args.keep_going:
            return 1
        if name == args.through:
            return 0
    missing = record()
    if args.replay_step or args.case:
        return int(any(not results[step["id"]]["passed"] for step in steps))
    return int(bool(missing))


if __name__ == "__main__":
    raise SystemExit(main())
