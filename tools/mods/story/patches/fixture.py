"""Sign the public examples and private negative fixtures. No game data needed."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parents[1]
BASE = "pal4.base"


def write(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, sort_keys=True, separators=(",", ":")), encoding="utf8")


def request(args):
    response = subprocess.run(args, capture_output=True)
    if response.returncode:
        raise RuntimeError((response.stdout + response.stderr).decode("utf8", "replace")[:1800])
    return json.loads(response.stdout)["data"]


def prepare(a):
    root = a.output.resolve()
    if root.is_relative_to(TOOLS.parents[1]):
        raise ValueError("Use an external private test directory")
    root.mkdir(parents=True, exist_ok=False)
    catalog = root/"artifacts"
    catalog.mkdir()
    trust = {BASE: json.loads((a.base/"trust.json").read_bytes())[BASE]}
    shutil.copyfile(a.base/"library"/(BASE+".p4mod"), catalog/(BASE+".p4mod"))
    projects = [HERE/name for name in ("classic.xuliang", "demo.pacing", "demo.duel.action")]

    # A third-party patch can agree on argument 0 or edit a different slot.
    # Slot 2 is synthetic: replay/VM validation only, never used in the live trial.
    for name, original, replacement in (
        ("test.slot", [2573, 1], [2573, 2]),
        ("test.conflict", [2573, 1], [2574, 1]),
        ("test.drift", [2574, 1], [2726, 1]),
    ):
        project = root/name
        (project/"content").mkdir(parents=True)
        manifest = json.loads((projects[0]/"mod.json").read_bytes())
        manifest.update(id=name, resources={"story/patch/"+name.replace(".", "_"):"content/patch.json"})
        write(project/"mod.json", manifest)
        doc = json.loads((projects[0]/"content/patch.json").read_bytes())
        doc["edits"][0].update(expected=original, args=replacement)
        write(project/"content/patch.json", doc)
        projects.append(project)
    for project in projects:
        report = request([sys.executable, "-B", TOOLS/"build.py", project, catalog/(project.name+".p4mod"),
                          "--host", a.host, "--key", a.key])
        assert report["id"] == project.name
        trust[project.name] = report["publicKey"]

    for name, enabled in {
        "base": [],
        "classic": ["classic.xuliang"],
        "pacing": ["demo.pacing"],
        "merged": ["classic.xuliang", "demo.pacing", "test.slot"],
        "duel": ["demo.duel.action"],
        "drift": ["test.drift"],
        "conflict": ["classic.xuliang", "test.conflict"],
    }.items():
        folder = root/name
        library = folder/"library"
        library.mkdir(parents=True)
        ids = [BASE, *enabled]
        for pack in ids:
            shutil.copyfile(catalog/(pack+".p4mod"), library/(pack+".p4mod"))
        write(folder/"trust.json", {key:trust[key] for key in ids})
        write(folder/"profile.json", dict(base=BASE, enabled=enabled))
        if name == "conflict":
            continue  # Rejected during planning on the new host.
        plan = request([a.host, "plan", library, folder/"trust.json", folder/"profile.json"])
        write(folder/"profile.lock", plan["lock"])
        print(name, plan["lockSha256"])


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for option in ("host", "key", "base", "output"):
        p.add_argument("--"+option, type=Path, required=True)
    prepare(p.parse_args())
