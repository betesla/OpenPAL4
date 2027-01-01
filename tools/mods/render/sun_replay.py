"""Sign isolated lighting variants, then check GPU evidence from the real field player."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys

from lighting_evidence import audit, gpu_samples

HERE = Path(__file__).resolve().parent
LIB = HERE.parent / "library"
sys.path[:0] = [str(LIB), str(LIB / "tests")]
from assemble import BASE, ROOT, check, read, run, save, sha
from compare_battle import inspect


def make_profiles(a):
    """Use the offline author SDK, not the engine build tree. Never edit the original project."""
    check(not a.out.resolve().is_relative_to(ROOT), "profiles must be private")
    a.out.mkdir(parents=True)
    key = read(a.base / "trust.json")[BASE]
    for tier in ("query", "raster", "off"):
        target = a.out / tier
        project = a.out / ("src-" + tier)
        shutil.copytree(a.sdk.parent / "samples/render/demo.sun", project)
        filename = project / "content/lighting.json"
        light = read(filename)
        light.update(mode=tier, audit=tier != "off")
        save(filename, light)
        lib = target / "library"
        lib.mkdir(parents=True)
        shutil.copyfile(a.base / "library" / (BASE + ".p4mod"), lib / (BASE + ".p4mod"))
        output = lib / "demo.sun.p4mod"
        built = run(sys.executable, "-B", a.sdk / "build.py", project, output,
                    "--host", a.host, "--key", a.key)
        check(built["digest"] == sha(output) and built["id"] == "demo.sun", "archive identity")
        trust = {BASE: key, "demo.sun": built["publicKey"]}
        enabled = ["demo.sun"]
        if a.points and tier != "off":
            points = a.out / ("lanterns-" + tier)
            shutil.copytree(a.sdk.parent / "samples/examples/points", points)
            spec = points / "content/points.json"
            save(spec, dict(read(spec), mode=tier, audit=True))
            addon = read(points / "mod.json")["id"]
            filename = lib / (addon + ".p4mod")
            info = run(sys.executable, "-B", a.sdk / "build.py", points, filename,
                       "--host", a.host, "--key", a.key)
            check(info["digest"] == sha(filename) and info["id"] == addon, "point archive identity")
            trust[addon] = info["publicKey"]
            enabled.append(addon)
            print(tier, addon, sha(filename))
        save(target / "trust.json", trust)
        save(target / "profile.json", dict(base=BASE, enabled=enabled))
        result = run(a.host, "apply", lib, target / "trust.json", target / "profile.json", target / "profile.lock")
        check(result["active"] and result["lock"]["resources"]["render/light/sun"] == "demo.sun",
              "lighting provider not selected")
        if len(enabled)>1:
            check(result["lock"]["resources"]["render/light/points"] == enabled[1], "point light not selected")
        print(tier, sha(output), result["lockSha256"])


def verify(a):
    android = a.platform == "android"
    evidence = inspect(a.result, a.profile, android)
    reference = inspect(a.baseline, a.stock, android)
    for k in ("before", "after", "source", "combatSeed", "enemies", "rates", "victory"):
        check(evidence[k] == reference[k], "rendering changed battle state: " + k)
    logs = a.result if android else a.result / "logs"
    runtime = (logs / "runtime.log").read_text("utf8", errors="replace")
    if a.tier != "off":
        check("directional requested=" + a.tier in runtime and "audit=1" in runtime, "lighting not activated")
    else:
        check("directional requested=" not in runtime, "unexpected light enabled")
    text = (a.result / ("render-process.log" if android else "stderr.txt")).read_text("utf8", errors="replace")
    summary = audit(text, a.tier, a.expect, a.require_actors)
    if a.points:
        path = HERE.parent / "examples/points"
        mode = "fallback" if a.tier=="query" and a.expect=="raster" else a.tier
        gpu = a.result / ("render-process.log" if android else "stderr.txt")
        flags = ["--follow"] if mode!="off" else []
        if mode=="query":
            flags += ["--require-hit","--soft","--moving"]
        if a.cast:
            flags.append("--cast")
        subprocess.run([sys.executable, "-B", path/"verify.py", logs/"runtime.log", gpu,
                        "--mode", mode, *flags], check=True)
        if mode!="off":
            subprocess.run([sys.executable, "-B", path/"verify_receivers.py", gpu,
                            "--mode", mode, "--body", *a.receivers, "--shadow"], check=True)
        summary["pointMode"]=mode
        summary["receiverClasses"]=a.receivers if mode!="off" else []
        summary["requiredLiveCast"]=a.cast
    summary.update(gpu=gpu_samples(text), lock=evidence["lock"], source=evidence["source"], platform=a.platform, requested=a.tier)
    save(a.result / "lighting.json", summary)
    print(summary)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    tasks = cli.add_subparsers(required=True)
    pack = tasks.add_parser("build")
    for field in ("host", "sdk", "base", "out", "key"):
        pack.add_argument("--" + field, required=True, type=Path)
    pack.add_argument("--points",action="store_true",help="also build dynamic light scripts from this SDK")
    pack.set_defaults(func=make_profiles)
    test = tasks.add_parser("verify")
    for field in ("profile", "result", "stock", "baseline"):
        test.add_argument("--" + field, required=True, type=Path)
    test.add_argument("--tier", required=True, choices=("off", "raster", "query"))
    test.add_argument("--platform", required=True, choices=("windows", "android"))
    test.add_argument("--expect", required=True, choices=("off", "raster", "ray"))
    test.add_argument("--require-actors", action="store_true")
    test.add_argument("--points",action="store_true")
    test.add_argument("--receivers",nargs="+",choices=("skin","object"),default=["skin","object"])
    test.add_argument("--cast",action="store_true")
    test.set_defaults(func=verify)
    args = cli.parse_args()
    if getattr(args,"cast",False) and (not args.points or args.tier=="off"):
        cli.error("--cast requires --points on an active lighting tier")
    args.func(args)
