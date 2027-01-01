"""Generate isolated, disposable signed ABI contracts. No game assets or playable mods."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

TOOLS = Path(__file__).resolve().parents[3] / "tools/mods"


def write(path, obj):
    path.write_text(json.dumps(obj, separators=(",", ":")), encoding="utf8")


def p1(surface, manifest, files):
    rows = json.loads(surface.read_bytes())["functions"]
    seek, = [row for row in rows
             if row["source"] == "game/core/resources/package.cpp"
             and row["signature"] == "pal4::portable::PackageMemberStream::Seek(std::uint64_t)"
             and {"android", "windows"} <= set(row["platforms"])]
    for channel, phase, handler in (("arg0", "before", "seekOffset"),
                                    ("replace", "replace", "seekFails")):
        site = seek["sites"][channel]
        manifest["hooks"].append(dict(target=site["target"], fingerprint=site["fingerprint"],
                                      phase=phase, handler=handler))
    manifest["provides"].update({
        "party.actions": dict(version="1.0.0", multi=True, methods=["recruit", "one"]),
        "battle.framework": dict(version="1.0.0", multi=False,
                                 methods=["initiative", "choose", "impact", "settle"])})
    manifest["resources"].update({"party/demo": "content/party.json",
                                  "scene/demo": "content/scene.json",
                                  "battle/framework": "content/battle.json"})
    files["src/main.ts"] += b"""
function seekOffset(n:number):number{return n===71337 ? n+11 : n;}
function seekFails(n:number):number{throw new Error("probe seek fallback");}
function recruit(n:number):number{return n===0 ? 1 : 0;}
function one(n:number):number{return n===1 ? 1 : 0;}
function initiative(n:number):number{return n+1;}
function choose(n:number):number{return 1;}
function impact(n:number):number{return n+3;}
function settle(n:number):number{return n;}
"""
    def action(event, handler, result, op, **fields):
        return dict(event=event, handler=handler, result=result,
                    commands=[dict(op=op, id="guest", **fields)])
    files["content/party.json"] = dict(
        schema=1, characters=[dict(id="guest", name="Guest", model="107", hp=100, mp=11,
                                   attack=20, defense=8, speed=18)],
        gear={"blade": dict(attack=5, skills=["bolt"])},
        actions=[action("load", "recruit", 1, "join"),
                 action("ui", "accept", 11, "learn", skill="cue"),
                 action("scene", "one", 1, "learn", skill="scene"),
                 action("battle", "one", 1, "equip", slot="hand", item="blade"),
                 action("victory", "one", 1, "learn", skill="earned")])
    files["content/scene.json"] = dict(
        schema=1, duration=2, controls={"play": "accept"},
        camera=[[0, 0, -40, 20, 0, 0, 0], [2, 4, -40, 20, 4, 0, 0]],
        actors=[dict(id="lead", party="probe.first:guest",
                     path=[[0, 0, 0, 0, 0], [2, 4, 0, 0, 60]],
                     clips=[dict(at=0, clip="c01", loop=True)])])
    files["content/battle.json"] = dict(
        format=1, schedule="round", automatic=True, maxTurns=10,
        skills=[dict(id="bolt", name="Bolt", target="enemy", power=120, cost=4)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("host", "clang", "classic", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--surface", type=Path, help="Enable cross-platform native and party/scene/battle contracts")
    parser.add_argument("--frames",action="store_true",help="Also exercise the typed frame ABI on signed TS and Wasm")
    parser.add_argument("--p2",action="store_true",help="Include open-ABI, service, ownership and reload checks")
    args = parser.parse_args()
    if args.p2 and not (args.frames and args.surface):
        parser.error("--p2 requires --frames and --surface")
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    store = out / "store"
    store.mkdir()
    library = out / "active/library"
    library.mkdir(parents=True)
    trust = json.loads((args.classic / "trust.json").read_bytes())
    base = "pal4.base.p4mod"
    shutil.copyfile(args.classic / "library" / base, library / base)

    def cli(*command, error=None):
        result = subprocess.run([args.host, *command], capture_output=True, timeout=45)
        response = json.loads(result.stdout)
        if error:
            if response.get("error", {}).get("code") != error:
                raise RuntimeError(response)
            return
        if not response["ok"]:
            raise RuntimeError(response)
        return response["data"]

    sites = cli("engine-list")
    speed = "@engine/player::moveSpeed(i32)->i32"
    wait = "@engine/script::waitMs(i32)->i32"
    action = "@engine/ui::action(i32)->i32"

    def hook(target, phase, handler):
        return dict(target=target, phase=phase, handler=handler, fingerprint=sites[target]["fingerprint"])

    def block(data):
        name = hashlib.sha256(data).hexdigest()
        (store / name).write_bytes(data)
        return name

    width = 1 << 20
    repeat = block(b"a" * width)
    tail = block(b"end!")
    descriptor = dict(schema=1, size=(9 << 30) + 4, chunkSize=width, chunks=[repeat] * 9216 + [tail])
    panel = dict(format=1, id="test", controls=[dict(type="button", id="a", text="A", action="accept",
                 value=7, bindings=["key:F6", "pad:X"], x=10, y=30, width=90, height=45)])
    with tempfile.TemporaryDirectory(dir=out) as temp:
        tmp = Path(temp)
        key = tmp / "key.pem"
        public = subprocess.check_output(["node", TOOLS / "sign.cjs", "keygen", key]).decode().strip()

        def package(name, manifest, files):
            project = tmp / name
            project.mkdir()
            write(project / "mod.json", dict(format=1, id=name, version="1.0.0",
                  hostApi="^1.0.0", role="extension", **manifest))
            for file, body in files.items():
                path = project / file
                path.parent.mkdir(exist_ok=True)
                if isinstance(body, bytes):
                    path.write_bytes(body)
                else:
                    write(path, body)
            subprocess.run([sys.executable, "-B", TOOLS / "build.py", project, library / (name+".p4mod"),
                            "--host", args.host, "--key", key, "--clang", args.clang], check=True,
                           stdout=subprocess.DEVNULL)
            trust[name] = public

        manifest = dict(entry="src/main.ts", provides={
            "ui.actions": dict(version="1.0.0", multi=True, methods=["accept"])},
            hooks=[hook(speed,"before","increment"), hook(wait,"replace","half"), hook(action,"after","increment")],
            resources={"ui/panels/test":"content/panel.json", "vfs/data/check.bin":"content/check.bin",
                       "stream/data/large.bin":"content/large.json"})
        files = {"src/main.ts": b"""function init():number{return 0;}
function increment(n:number):number{return n+1;}
function half(n:number):number{return n>>1;}
function accept(n:number):number{return n+3;}""",
             "content/panel.json":panel, "content/check.bin":b"\0\xffA", "content/large.json":descriptor}
        if args.surface:
            p1(args.surface, manifest, files)
        wasm=dict(wasmSource="src/contract.c",hooks=[hook(speed,"after","twice"),hook(wait,"replace","twice")])
        wasm_files={"src/contract.c": b"int init(void){return 0;}\nint twice(int n){return n*2;}\n"}
        if args.frames:
            from typed_fixture import add_frames
            add_frames(args.surface,manifest,files,wasm,wasm_files)
        if args.p2:
            from object_fixture import add_objects
            from typed_fixture import add_compound
            from p2_services import add
            add_objects(manifest,files,wasm,wasm_files)
            add_compound(args.surface,manifest,files)
        package("probe.first", manifest, files)
        package("probe.second",wasm,wasm_files)
        package("probe.conflict", dict(resources={"ui/panels/second":"content/panel.json"}),
                {"content/panel.json":panel})
        extras=add(package) if args.p2 else []

    active = library.parent
    write(active / "trust.json",trust)
    profile = dict(base="pal4.base",enabled=["probe.first","probe.second",*extras])
    def plan(error=None):
        write(active/"profile.json",profile)
        return cli("plan",library,active/"trust.json",active/"profile.json",error=error)
    plan("replacement.choice")
    profile["replacements"] = {wait:"probe.first/half"}
    profile["enabled"].append("probe.conflict")
    plan("ui.invalid")
    profile["enabled"].pop()
    resolved = plan()
    if resolved["streams"] != {repeat:width,tail:4}:
        raise RuntimeError("unexpected chunk closure")
    if args.surface:
        for row in manifest["hooks"]:
            if not row["target"].startswith("@engine/native::"):
                continue
            handlers = resolved["lock"]["hooks"][row["target"]][row["phase"]]
            if handlers != ["probe.first/" + row["handler"]]:
                raise RuntimeError("unexpected native site selection")
        print("P1: signed party, scene, battle and native Seek argument/replace hooks")
    write(active/"lock.json",resolved["lock"])
    if args.frames:
        # Preserve every mounted resource. Only the Wasm hook provider leaves.
        hot=out/"ts-only"
        shutil.copytree(library,hot/"library")
        write(hot/"trust.json",trust)
        keep=["probe.first"]
        if args.p2:keep.append("probe.fastjs")
        write(hot/"profile.json",dict(base="pal4.base",enabled=keep))
        write(hot/"lock.json",cli("plan",hot/"library",hot/"trust.json",hot/"profile.json")["lock"])
    clean = out / "clean"
    (clean/"library").mkdir(parents=True)
    shutil.copyfile(library/base,clean/"library"/base)
    write(clean/"trust.json",{"pal4.base":trust["pal4.base"]})
    write(clean/"profile.json",dict(base="pal4.base",enabled=[]))
    write(clean/"lock.json",cli("plan",clean/"library",clean/"trust.json",clean/"profile.json")["lock"])
    print("OK: TS + wasm, replacement.choice, ui.invalid, 9 GiB + 4 bytes, lock",resolved["lockSha256"])


if __name__ == "__main__":
    main()
