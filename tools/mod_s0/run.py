"""Recheck the prebuilt Windows + WSL S0 lab. No game launch or player slot access."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent


def require(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def run(log, *args, expect_error=None):
    print(f"Checking {log.stem}", flush=True)
    result = subprocess.run(list(map(str, args)), capture_output=True, timeout=420)
    log.write_bytes(result.stdout)
    log.with_suffix(".stderr").write_bytes(result.stderr)
    if expect_error:
        require(result.returncode != 0 and expect_error in result.stderr,
                f"expected diagnostic missing: {log}")
    else:
        require(result.returncode == 0, f"exit {result.returncode}: see {log} and {log.with_suffix('.stderr')}")
    return result.stdout


def core_tests(lab, out, data, dat):
    core = lab / "core"
    legacy = out / "before" / "save" / "0.dat"
    legacy.parent.mkdir(parents=True)
    original = digest(dat)
    shutil.copyfile(dat, legacy)
    exe = core / "pal4_game_save_snapshot_contract.exe"

    def inspect(label, folder):
        snapshot = run(out / (label + ".log"), exe, data, folder, "--inspect-slot0")
        require(b"slot=0 world=" in snapshot and b"complete_original_saves=1" in snapshot,
                "slot 0 not fully decoded")
        return snapshot

    run(out / "combat.log", sys.executable, "-B", HERE / "combat/replay.py",
        core / "pal4_combat_actor_start_contract.exe", data, "--output", out / "combat",
        "--baseline", HERE / "combat/m01.json")
    dialogue = run(out / "dialogue.log", "ctest", "--test-dir", core, "-V", "-R",
                   "^pal4_portable_script_stack_contract$", "--no-tests=error",
                   "--repeat", "until-fail:2", "-j1")
    require(dialogue.count(b"dialogue: lines=1 waits=1 wrong_and_duplicate_rejected=1 progress=10->17") == 2,
            "missing dialogue replay")
    before = inspect("original-1", out / "before")
    require(before == inspect("original-2", out / "before"), "unstable save snapshot")
    run(out / "layers.log", sys.executable, "-B", HERE / "save/test_lab.py", "--base-dat",
        legacy, "--temp-root", out, "--evidence", out / "layers")
    after = inspect("returned", out / "layers")
    save = read(out / "layers/summary.json")
    require(original == digest(dat) == digest(legacy) == digest(out / "layers/save/0.dat") and before == after,
            "numbered save changed")
    require(save["fault_scenarios"]["child_exit_before_publish"] == 77, "fault test missing")
    return dict(attack="two runs matched M01", dialogue="two runs matched 10->17",
                datSha256=original, snapshotSha256=hashlib.sha256(before).hexdigest(),
                layerProgress=save["reinstalled"]["view"]["victories"],
                restoredB=save["b_reinstalled"], stateModel="synthetic, DAT opaque")


def runtime(lab, out, distro):
    run(out / "hooks.log", sys.executable, "-B", HERE / "runtime/verify.py",
        lab / "package/rules.p4s0", lab / "host-win/s0-runtime.exe",
        "--arm", lab / "host-arm/s0-runtime", "--distro", distro, "--output", out / "hooks")
    result = read(out / "hooks/report.json")
    require(result["matched"] and result["runs"]["linux-arm64-qemu"]["matchingRuns"] == 2,
            "cross-architecture comparison missing")
    return result


def shader(lab, out, distro, validator):
    win = lab / "shader/build/Release"
    source = HERE / "shader"
    run(out / "gpu.log", win / "mod_s0_shader.exe", source, out / "gpu")
    gpu = read(out / "gpu/report.json")
    level = gpu["wetLevel"]
    draws = gpu["draws"]
    require(gpu["result"] == "pass" and [d["case"] for d in draws] == ["dry", "wet", "warm", "bad", "edited"]
            and all(d["pixelsChecked"] == 4096 for d in draws), "GPU sequence incomplete")
    wsl = ["wsl.exe", "-d", distro, "--exec"]

    def linux(path):
        return subprocess.run(wsl + ["wslpath", "-u", str(path.resolve())], check=True,
                              capture_output=True, timeout=30).stdout.decode().strip()

    spv = out / "arm.spv"
    arm = run(out / "arm-compile.log", *wsl, "qemu-aarch64-static", "-L", "/usr/aarch64-linux-gnu",
              linux(lab / "gl-arm/s0-compile"), linux(source), level, linux(spv))
    require(b"distinct=3 badSourceRejected=1" in arm, "ARM compiler did not exercise invalid input")
    run(out / "validate.log", validator, "--target-env", "vulkan1.0", spv)
    check = win / "mod_s0_check_arm.exe"
    pixels = run(out / "arm-readback.log", check, spv, level)
    require(b"pixelsChecked=4096 frame=17" in pixels, "ARM output not checked")
    run(out / "wrong-level.log", check, spv, level + 1, expect_error=b"pixel mismatch")
    return dict(device=gpu["device"], level=level, winPixels=sum(d["pixelsChecked"] for d in draws),
                armSpirvSha256=digest(spv), compiler="Linux ARM64 QEMU", readback="Windows GPU",
                armPixels=4096, wrongLevelRejected=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for opt in ("lab", "data", "dat", "validator", "output"):
        parser.add_argument("--" + opt, type=Path, required=True)
    parser.add_argument("--distro", default="Ubuntu")
    args = parser.parse_args()
    out = args.output.resolve()
    lab = args.lab.resolve(strict=True)
    out.mkdir(exist_ok=False, parents=True)
    report = dict(startedUtc=datetime.now(timezone.utc).isoformat(),
                  scope="headless Windows + Linux ARM64 QEMU; excludes Q01 and physical mobile/console devices")
    report["coreAndSave"] = core_tests(lab, out, args.data.resolve(strict=True), args.dat.resolve(strict=True))
    report["runtime"] = runtime(lab, out, args.distro)
    report["shader"] = shader(lab, out, args.distro, args.validator.resolve(strict=True))
    report["finishedUtc"] = datetime.now(timezone.utc).isoformat()
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("Probes passed:", out / "report.json")


if __name__ == "__main__":
    main()
