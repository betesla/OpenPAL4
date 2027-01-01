"""Compare real signed, typed probe runs. No builds, devices, or package writes."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re

CASES = ("frame factory destroy", "native Seek(71337)->71348",
         "frame TS/Wasm next original replace", "resource detach rejected; live Wasm detach/reattach",
         "party scene battle service native unload", "mixed-hooks replacement")


def timing(path, digest):
    text = path.read_text(encoding="utf-8")
    if "FAIL" in text or f'lock="{digest}"' not in text or any(
            "PASS " + case not in text for case in CASES):
        raise ValueError(f"{path}: wrong lock or incomplete probe")
    ns = {}
    for mode, count in (("signed-mixed", 100), ("detached", 100000)):
        hits = re.findall(rf"^BENCH Seek {mode} median_ns=(\S+) n={count} repeats=5$", text, re.M)
        if len(hits) != 1 or not math.isfinite(float(hits[0])) or float(hits[0]) <= 0:
            raise ValueError(f"{path}: missing/nonpositive {mode} timing")
        ns[mode] = float(hits[0])
    return ns


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("pc_plan", "android_plan", "pc_log", "android_log", "rebuild_log", "fixture"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--prior", type=Path, help="Previous JSON output for comparable hardware")
    parser.add_argument("--max-factor", type=float, help="Optional median slowdown limit vs --prior")
    args = parser.parse_args()
    pc, android = (p.read_bytes().strip() for p in (args.pc_plan, args.android_plan))
    if pc != android:
        raise ValueError("Complete plan differs, not just comparing lock hashes")
    plan = json.loads(pc)["data"]
    digest = plan["lockSha256"]
    if plan["lock"] != json.loads((args.fixture/"active/lock.json").read_bytes()):
        raise ValueError("Active fixture lock differs")
    artifact = args.fixture/"active/library/probe.first.p4mod"
    signed = hashlib.sha256(artifact.read_bytes()).hexdigest()
    rebuilt = args.rebuild_log.read_text(encoding="utf-8")
    if not re.search(rf"PASS recompiled and restored [0-9a-f]{{16}} {signed}\b", rebuilt) or \
            "REBUILT-BODY-71348" not in rebuilt or f'lock="{digest}"' not in rebuilt:
        raise ValueError("Missing unchanged signed-package rebuild proof")
    times = {"windows": timing(args.pc_log,digest), "android": timing(args.android_log,digest)}
    if args.prior or args.max_factor is not None:
        if not args.prior or not args.max_factor or not math.isfinite(args.max_factor) or args.max_factor < 1:
            parser.error("Use --prior with a finite --max-factor of at least one")
        old = json.loads(args.prior.read_bytes())["medianNs"]
        for platform, result in times.items():
            for mode, ns in result.items():
                if ns > old[platform][mode] * args.max_factor:
                    raise ValueError(f"{platform} {mode} regression: {ns} ns")
    print(json.dumps(dict(lock=digest, signedPackage=signed,
                          planSha256=hashlib.sha256(pc).hexdigest(), medianNs=times), indent=2))


if __name__ == "__main__":
    main()
