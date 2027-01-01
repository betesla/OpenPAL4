"""Build an isolated pair of signed P5 resources and two test profiles."""
import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODS = HERE.parents[2]


def run(*args):
    return subprocess.run(args, check=True, capture_output=True, timeout=120).stdout


def write(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf8")


def end_early(src):
    """Use the real native integrator's threshold, not a synthetic map arrival."""
    hooks = json.loads((HERE.parents[1] / "view/swordflight/mod.json").read_bytes())["hooks"]
    (src / "src").mkdir(parents=True)
    write(src / "mod.json", dict(format=1, id="test.route.short", role="extension", version="1.0.0",
          hostApi="^1.0.0", entry="src/main.ts",
          hooks=[h for h in hooks if h["handler"] in ("accepted", "flightStep")]))
    (src / "src/main.ts").write_text("""
let distance = 0, calls = 0;
function init(): number { return 1; }
function accepted(token: number): number {
    if (modFrame<boolean>(token,{op:"result"}) && modFrame<boolean>(token,{op:"get",index:0})) {
        const self = modFrame<number>(token,{op:"self"});
        distance = modFrame<number>(token,{op:"read",handle:self,field:"threshold_"});
        calls = 0;
    }
    return token;
}
function flightStep(token: number): number {
    const step = modFrame<number>(token,{op:"result"});
    const delta = modFrame<number>(token,{op:"get",index:1});
    // Leave the first two complete XY steps untouched for image capture.
    if (++calls > 4 && distance > 0 && delta > 0) {
        modFrame(token,{op:"return",value:step*Math.max(1,distance/(delta*0.1)-1.99)});
    }
    return token;
}
""", encoding="utf8")
    return src


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--edge-cases", action="store_true", help="Add missing modal and early arrival test profiles")
    for name in ("host", "base", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    root = args.out.resolve()
    root.mkdir(parents=True, exist_ok=False)
    key = root / "private.pem"
    run("node", MODS / "sign.cjs", "keygen", key)
    trust = {"pal4.base": json.loads((args.base / "trust.json").read_bytes())["pal4.base"]}
    cases = {"base": [], "views": [HERE / "first_person", HERE / "swordflight"]}
    if args.edge_cases:
        cases["missing"] = [HERE / "first_person"]
        cases["quick"] = [*cases["views"], end_early(root / "short-source")]
    for case, projects in cases.items():
        dst = root / case
        lib = dst / "library"
        lib.mkdir(parents=True)
        shutil.copyfile(args.base / "library/pal4.base.p4mod", lib / "pal4.base.p4mod")
        enabled = []
        if projects:
            for project in projects:
                doc = json.loads((project / "mod.json").read_bytes())
                name = doc["id"]
                path = lib / (name + ".p4mod")
                signed = json.loads(run(sys.executable, "-B", MODS / "build.py", project,
                                        path, "--host", args.host, "--key", key))
                trust[name] = signed["data"]["publicKey"]
                enabled.append(name)
        write(dst / "trust.json", trust)
        write(dst / "profile.json", dict(base="pal4.base", enabled=enabled))
        for op in ("apply", "replay"):
            result = json.loads(run(args.host, op, lib, dst / "trust.json",
                                    dst / "profile.json", dst / "profile.lock"))
            if not result["ok"]:
                raise ValueError(result)
            write(dst / (op + ".json"), result["data"])
        resources = json.loads((dst / "profile.lock").read_bytes())["resources"]
        if [resources[k] for k in ("view/observer", "view/modal") if k in resources] != enabled[:2]:
            raise ValueError("Unexpected resource winners")
        print(dst, enabled)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as e:
        raise SystemExit((e.stderr or e.stdout).decode("utf8", "replace")[:1200]) from e
