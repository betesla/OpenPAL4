"""Additional provider migration test. Uses a disposable copy of the P2 fixture, never its store."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

TOOLS = Path(__file__).resolve().parents[3] / "tools/mods"


def exercise(host, clang, active, tmp):
    library = tmp / "library"
    library.mkdir()
    key = tmp / "dev.pem"
    public = subprocess.check_output(["node", TOOLS / "sign.cjs", "keygen", key]).decode().strip()
    trust = json.loads((active / "trust.json").read_bytes())
    for name in ("pal4.base", "probe.fastjs", "probe.decorate"):
        shutil.copyfile(active / "library" / (name + ".p4mod"), library / (name + ".p4mod"))

    def sign(name, file, source, **metadata):
        project = tmp / name
        (project / "src").mkdir(parents=True)
        (project / file).write_text(source, encoding="utf8")
        manifest = dict(format=1, id=name, role="extension", version="1.0.0", hostApi="^1.0.0", **metadata)
        manifest["wasmSource" if file.endswith(".c") else "entry"] = file
        (project / "mod.json").write_text(json.dumps(manifest), encoding="utf8")
        subprocess.run([sys.executable, "-B", TOOLS / "build.py", project, library / (name + ".p4mod"),
                        "--host", host, "--key", key, "--clang", clang], check=True, timeout=60)
        trust[name] = public

    api = "probe.chain"
    target = "@service/probe.chain::compute(i32)->i32"
    js, wasm = "probe.fastjs", "probe.backup"
    sign(wasm, "src/backup.c", """
int init(void){return 0;}
int compute(int x){return 10*x;}
static int slots[4096];
int pal4_batch_buffer(int n){return n==3 ? 1 : (int)slots;}
int computeBatch(int* p,int n){
    for(int i=0;i<n;++i)p[i]=compute(p[i]);
    return n==1 ? 0 : n;
}
""", provides={api: dict(version="1.3.0", methods=["compute"], batches=dict(compute="computeBatch"))})
    sign("probe.side", "src/main.ts", """
function init():number { return modSetting("early") ? modService("probe.chain","compute",3) : 0; }
function add(n:number):number { return n+7; }
function user(n:number):number { return modService("probe.chain","compute",n); }
""", requires=dict(interfaces={api: "^1.0.0"}), settings=dict(early=dict(type="bool", default=False)),
         provides={"probe.consumer": dict(version="1.0.0", methods=["user"])},
         hooks=[dict(target=target, phase="after", handler="add")])
    trust_file = tmp / "trust.json"
    trust_file.write_text(json.dumps(trust), encoding="utf8")
    steps = []

    def emit(command, **expected):
        steps.append((command, expected))

    def switch(tag, owner=None, extension="probe.side", error=None, **extra):
        profile = dict(base="pal4.base", enabled=[js, wasm] + ([extension] if extension else []), **extra)
        if owner:
            profile["providers"] = {api: owner}
        emit(dict(op="activate", request=tag, profile=profile), error=error)

    def consumer(expected):
        emit(dict(op="service.call", api="probe.consumer", handler="user", value=3), result=expected)

    def compute(**expected):
        emit(dict(op="service.call", api=api, handler="compute", value=3), **expected)

    def vector(values, **expected):
        emit(dict(op="service.batch", api=api, handler="compute", values=values), **expected)

    switch("ambiguous", error="provider.choice")
    switch("primary", js)
    consumer(13)
    compute(provider=js, result=13)
    # A direct QuickJS C constructor must receive the full argument tuple.
    # A stale or implicit zero view used to leave even a two-item batch untouched.
    for sample in ([0], [-1, 0], [-(1 << 31), 101, (1 << 31) - 1]):
        expected = [((x * 3 + 7 + 2**31) % 2**32) - 2**31 for x in sample]
        for mode in ("scalar", "batch"):
            emit(dict(op="service.batch", api="probe.batch", handler="scale", owner=js,
                      values=sample, mode=mode), mode=mode, result=expected)
    switch("staging-denied", wasm, settings={"probe.side": dict(early=True)}, error="service.unavailable")
    compute(provider=js, result=13)
    switch("migrated", wasm)
    consumer(37)
    compute(provider=wasm, result=37)
    emit(dict(op="service.call", api=api, owner=js, handler="compute", value=3), error="service.unavailable")
    vector([3, 4], mode="scalar", result=[37, 47])
    switch("replace", wasm, "probe.decorate")
    compute(provider=wasm, result=25)
    switch("detached", wasm, None)
    vector([3, 4], mode="batch", result=[30, 40])
    vector([1], error="GUEST_CALL")        # Short result.
    vector([1, 2, 3], error="GUEST_CALL")  # Misaligned workspace.
    compute(provider=wasm, result=30)
    switch("back", js, None)
    vector([3, 4], mode="batch", result=[6, 8])

    lines = "".join(json.dumps(cmd) + "\n" for cmd, _ in steps)
    run = subprocess.run([host, "session", library, trust_file], input=lines.encode(), capture_output=True,
                         timeout=60, check=True)
    ready, *answers = map(json.loads, run.stdout.splitlines())
    if ready.get("data") != {"protocol": 1} or len(answers) != len(steps):
        raise RuntimeError("invalid host session")
    generation = 0
    for (cmd, wanted), reply in zip(steps, answers):
        error = wanted.pop("error", None)
        if error:
            if reply.get("error", {}).get("code") != error:
                raise RuntimeError((cmd, error, reply))
            continue
        generation += cmd["op"] == "activate"
        actual = reply.get("data", {})
        if actual.get("generation") != generation or any(actual.get(k) != v for k, v in wanted.items()):
            raise RuntimeError((cmd, generation, wanted, reply))
    print(f"PASS {len(steps)} signed requests: TS -> Wasm provider rebind, rejected candidate, "
          "public hook migration, restore, bad Wasm buffers")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for label in ("host", "clang", "fixture"):
        parser.add_argument(label, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        exercise(args.host.resolve(), args.clang.resolve(), args.fixture.resolve() / "active", Path(temp))
