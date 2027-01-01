"""Build one signed M01 director, wallet, offer, wardrobe and story checkpoint."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

TOOLS = Path(__file__).resolve().parents[3] / "tools/mods"
OWNER = "probe.bundle"
TS = """function init():number{return 0;}
function press(n:number):number{return n;}
function direct(input:any):any {
    const commands:any[]=[];
    if(input.event==="choice"){
        commands.push({op:"wallet.reserve",amount:10,id:"entrance",ticket:"once"});
        commands.push({op:input.button===1?"wallet.cancel":"wallet.commit"});
    }
    commands.push({op:"ui.present",buttons:[{id:1,slot:0,text:"撤销试扣"},{id:2,slot:1,text:"试购 10 文"}]});
    return {state:{},commands};
}
"""


def write(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2), "utf8")


def request(*args):
    p = subprocess.run(args, stdout=subprocess.PIPE)
    if p.returncode:
        raise RuntimeError(p.stdout.decode("utf8", "replace")[:1200])
    value = json.loads(p.stdout)
    if "ok" in value:
        if not value["ok"]:
            raise RuntimeError(str(value)[:800])
        return value["data"]
    return value


def verify(host, root):
    """Exercise the signed reducer, not a surrogate for a player save."""
    def call(op, **fields):
        proc.stdin.write(json.dumps(dict(op=op, **fields)).encode() + b"\n")
        proc.stdin.flush()
        result = json.loads(proc.stdout.readline())
        if not result["ok"]:
            raise RuntimeError(str(result)[:600])
        return result["data"]

    with subprocess.Popen([host, "session", root / "library", root / "trust.json"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            assert json.loads(proc.stdout.readline())["ok"]
            call("activate", request="bundle1", profile=json.loads((root / "profile.json").read_bytes()),
                 lock=json.loads((root / "lock.json").read_bytes()))
            replies = []
            for slot in (None, 0, 1, 1):
                button = -1
                if slot is not None:
                    value = call("ui.action", owner=OWNER, handler="press", value=slot)["result"]
                    button = next(b["id"] for b in replies[-1]["commands"][-1]["buttons"] if b["slot"] == value)
                reply = call("service.json", api="scene.director", version="^1.0.0", owner=OWNER, handler="direct",
                             value={"event": "enter" if slot is None else "choice", "button": button, "state": {}})
                assert reply["provider"] == OWNER
                replies.append(reply["result"])
            assert replies[1]["commands"][1]["op"] == "wallet.cancel"
            assert replies[2]["commands"][1]["op"] == "wallet.commit"
            assert replies[2] == replies[3] and replies[2]["commands"][0]["ticket"] == "once"
            call("activate", request="bundle2", profile={"base": "pal4.base", "enabled": []})
            write(root / "commands.json", replies)
        finally:
            proc.stdin.close()
    assert proc.returncode == 0


def build(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    project, library = out / "project", out / "library"
    (project / "src").mkdir(parents=True)
    (project / "content").mkdir()
    library.mkdir()
    (project / "src/main.ts").write_text(TS, "utf8")
    resources = {
        "scene/checkout": dict(schema=1, map="M01/1", duration=2, actors=[],
                               camera=[[0, 0, 40, 180, 0, 0, -30]], controls=dict(choice="press"),
                               interaction=dict(director="direct", models={}, tracks={}, wallet=True)),
        "ui/panels/checkout": dict(format=1, id="checkout", scene="scene/checkout", controls=[
            dict(id=str(i), type="button", text=label, action="press", value=i,
                 x=6, y=80 + 48*i, width=135, height=44) for i, label in enumerate(("撤销试扣", "试购 10 文"))]),
        "economy/venue/" + OWNER: dict(schema=1, maxDebit=100),
        "actor/outfit": dict(role=101, appearance="bundle-default"),
        "economy/offer": dict(item=OWNER + "/charm", price=5, attack=1, event="charm-1"),
        "story/nodes/checkout": dict(format=1, module="M01", entry="func2003",
            when=[{"global": 0, "cmp": "eq", "value": 10600}],
            anchor=dict(op="giFlashOutBlack", occurrence=0, count=1, expected=[1.5, True, True]),
            steps=[dict(op="checkpoint", name="threshold"), dict(op="wait", seconds=0.25), dict(op="resume")]),
    }
    paths = {}
    for i, (key, doc) in enumerate(resources.items()):
        paths[key] = f"content/{i}.json"
        write(project / paths[key], doc)
    write(project / "mod.json", dict(format=1, id=OWNER, version="1.0.0", role="extension",
        hostApi="^1.0.0", requires=dict(packages={"pal4.base": "^1.0.0"}), resources=paths,
        entry="src/main.ts", provides={
            "ui.actions": dict(version="1.0.0", multi=True, methods=["press"]),
            "scene.director": dict(version="1.0.0", multi=True, structured=dict(direct=dict(input="json", output="json")))}))
    package = library / (OWNER + ".p4mod")
    report = request(sys.executable, "-B", TOOLS / "build.py", project, package, "--host", args.host, "--key", args.key)
    shutil.copyfile(args.base / "library/pal4.base.p4mod", library / "pal4.base.p4mod")
    trust = {"pal4.base": json.loads((args.base / "trust.json").read_bytes())["pal4.base"], OWNER: report["publicKey"]}
    write(out / "trust.json", trust)
    write(out / "profile.json", {"base": "pal4.base", "enabled": [OWNER]})
    plan = request(args.host, "plan", library, out / "trust.json", out / "profile.json")
    assert all(plan["lock"]["resources"][key] == OWNER for key in paths)
    write(out / "lock.json", plan["lock"])
    write(out / "profile.lock", plan["lock"])
    write(out / "plan.json", plan)
    verify(args.host, out)
    print(out, plan["lockSha256"], package.stat().st_size, "bytes")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    for key in ("host", "base", "key", "output"):
        ap.add_argument("--" + key, type=Path, required=True)
    build(ap.parse_args())
