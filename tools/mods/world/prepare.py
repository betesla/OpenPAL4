"""Build only the independent mini-world and its optional journal; no game installation."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import build


def plan(host, root, journal):
    profile = {"base": "lantern.isle", "enabled": ["lantern.log"] if journal else []}
    profile_file = root / "profile.json"
    profile_file.write_bytes(build.encode(profile))
    run = subprocess.run([host, "plan", root / "library", root / "trust.json", profile_file],
                         capture_output=True, timeout=30)
    response = json.loads(run.stdout)
    if run.returncode or not response["ok"]:
        raise RuntimeError(response)
    (root / "profile.lock").write_bytes(build.encode(response["data"]["lock"]))
    return response["data"]["lockSha256"]


def prepare(host, root, key=None):
    root.mkdir(parents=True, exist_ok=False)
    trust = {}
    with tempfile.TemporaryDirectory(dir=root) as temp:
        for name in ("lantern.isle", "lantern.log"):
            signing = key or Path(temp) / (name + ".pem")
            if key is None:
                build.sign("keygen", signing)
            cmd = [sys.executable, "-B", HERE.parent / "build.py", HERE / name,
                   root / "library" / (name + ".p4mod"), "--key", signing,
                   "--sdk", root / "sdk" / name, "--host", host]
            result = subprocess.run(cmd, stdout=subprocess.PIPE, timeout=90, check=True)
            report = json.loads(result.stdout)["data"]
            trust[name] = report["publicKey"]
    (root / "trust.json").write_bytes(build.encode(trust))
    print(json.dumps({"packages": sorted(trust), "lock": plan(host, root, True)}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, type=Path)
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--key", type=Path)
    args = parser.parse_args()
    prepare(args.host, args.root, args.key)
