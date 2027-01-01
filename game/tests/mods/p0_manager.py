"""Run signed PC install, conflicting activation, rollback and optional VK slot health."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

TOOLS = Path(__file__).resolve().parents[3] / "tools/mods"
sys.path.insert(0, str(TOOLS / "manager"))
from manager import Manager, ManagerError


def reject(action):
    try:
        action()
    except ManagerError as exc:
        return exc
    raise RuntimeError("unexpected success")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("host", "fixture", "output"):
        parser.add_argument(arg, type=Path)
    parser.add_argument("--vk", type=Path)
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    fx = args.fixture.resolve()
    active = fx / "active"
    manager = Manager(out / "pc", args.host)
    trust = json.loads((active / "trust.json").read_bytes())
    profile = json.loads((active / "profile.json").read_bytes())
    entries = []
    for name, key in trust.items():
        author = name.split(".")[0]
        manager.trust_author(author, author + ".", key)
        entries.append(dict(id=name, author=author, path=active / "library" / (name + ".p4mod"),
                            store=fx / "store"))
    approved = {"probe", "pal4"}
    missing = [dict(e, store=out / "absent") for e in entries]
    reject(lambda: manager.install_batch(missing, approved_authors=approved))
    if manager.status()["installed"]:
        raise RuntimeError("failed install left an index")
    manager.install_batch(entries, approved_authors=approved, validate_profile=profile)
    chosen = manager.preview(profile)
    result = manager.activate(chosen)
    if chosen["plan"]["lock"] != json.loads((active / "lock.json").read_bytes()):
        raise RuntimeError("independent native plan differs")
    reject(lambda: manager.preview({**profile, "replacements": {}}))
    reject(lambda: manager.preview({**profile, "enabled": [*profile["enabled"], "probe.conflict"]}))
    manager.activate(manager.preview({"base":"pal4.base","enabled":[]}))
    block = next(f for f in (out/"pc/generations/store").iterdir() if f.stat().st_size == 4)
    data = block.read_bytes()
    block.write_bytes(b"bad!")
    reject(manager.rollback)
    block.write_bytes(data)
    manager.rollback()
    if manager._state()["active"] != result["planned"]:
        raise RuntimeError("did not restore active generation")
    print("PASS signed install, conflicts, damaged block rejection, disable and rollback", result["lockSha256"])
    if args.vk:
        root = Path(chosen["root"])
        subprocess.run([sys.executable, "-B", TOOLS/"engines/verify_vk.py", "--exe", args.vk,
                        "--mod-root", root, "--lock", root/"lock.json", "--output", out/"health"],
                       check=True, stdout=subprocess.DEVNULL)
        print("PASS private VK engine health, bad candidate rejection, slot rollback")


if __name__ == "__main__":
    main()
