"""Exercise signed TS/Wasm structured providers in one real runtime session."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

TOOLS = Path(__file__).resolve().parents[3] / "tools/mods"
API = "probe.rules"
JS, WASM, LAYER = "probe.structjs", "probe.structwasm", "probe.structlayer"
INPUT = {"n": "i32", "tags?": ["string"]}
OUTPUT = {"x": "i32", "source": "string", "seen": "u32"}
SCORE = dict(input=INPUT, output=OUTPUT)
STATE = dict(version="1.0.0", schema={"hits": "u32"}, initial={"hits": 0})


def target(method):
    return "@service/" + API + "::" + method + "(json)->json"


def fingerprint(method):
    encoded = json.dumps([INPUT, OUTPUT], sort_keys=True, separators=(",", ":"))
    return hashlib.sha256(("pal4.service.json.v1:" + target(method) + ":" + encoded).encode()).hexdigest()


PROVIDER = r"""
interface Input {n:number; tags?:string[]}
interface Output {x:number; source:string; seen:number}
let entries=0;
function init():number{return 0;}
function score(arg:Input):Output {
    const hits=host.services({op:"service.state.get"}).result.hits+1;
    ++entries;
    host.services({op:"service.state.set",value:{hits:arg.n===-8 ? -1 : hits}});
    if(arg.n===-9)return {x:0,source:"bad",seen:-1};
    if(arg.n===-7)throw new Error("provider failed");
    return {x:arg.n+hits,source:"ts:"+entries,seen:hits};
}
function bonus(arg:Input):Output {return {x:arg.n+100,source:"ts",seen:0};}
"""

LAYER_SOURCE = r"""
interface Input {n:number; tags?:string[]}
interface Output {x:number; source:string; seen:number}
function init():number{return 0;}
function pre(arg:Input):Input {
    if(arg.n===50)throw new Error("before");
    return {...arg,n:arg.n+1};
}
function wrap(arg:Input):Output {
    const v=host.services({op:"service.next",value:arg}).result;
    if(arg.n===61)throw new Error("around");
    if(arg.n===71)host.services({op:"service.next",value:arg});
    return {...v,x:v.x+3};
}
function post(out:Output):Output {
    if(out.x===84+out.seen)return {...out,seen:-1};
    return {...out,x:out.x+4};
}
function instead(arg:Input):Output {return {x:arg.n*7,source:"substitute",seen:0};}
function relay(arg:Input):Output {
    return host.services({op:"service.json",api:"probe.rules",handler:"score",version:"^1.0.0",value:arg}).result;
}
"""

WASM_SOURCE = r"""
static char workspace[131072];
int init(void){return 0;}
int pal4_json_buffer(int bytes){return bytes>0&&bytes<=131072 ? (int)workspace : 0;}
int score(const char* in,int n,char* out,int cap){
    int i=0;
    while(i<n && in[i]!=':')++i;
    if(++i>=n || in[i]<'0' || in[i]>'9')return -1;
    if(in[i]=='9')return cap+1;
    static const char row[]="{\"seen\":0,\"source\":\"wasm\",\"x\":0}";
    if(cap<(int)sizeof(row))return -1;
    for(int j=0;j<(int)sizeof(row)-1;++j)out[j]=row[j];
    out[sizeof(row)-3]=in[i];
    return sizeof(row)-1;
}
int bonus(const char* in,int n,char* out,int cap){return score(in,n,out,cap);}
"""


def sign(host, clang, active, tmp):
    library = tmp / "library"
    library.mkdir()
    key = tmp / "key.pem"
    public = subprocess.check_output(["node", TOOLS / "sign.cjs", "keygen", key]).decode().strip()
    trust = json.loads((active / "trust.json").read_bytes())
    shutil.copyfile(active / "library/pal4.base.p4mod", library / "pal4.base.p4mod")

    def package(name, source, **metadata):
        project = tmp / name
        (project / "src").mkdir(parents=True)
        wasm = name == WASM
        entry = "src/main.c" if wasm else "src/main.ts"
        (project / entry).write_text(source, encoding="utf8")
        manifest = dict(format=1, id=name, role="extension", version="1.0.0", hostApi="^1.0.0", **metadata)
        manifest["wasmSource" if wasm else "entry"] = entry
        (project / "mod.json").write_text(json.dumps(manifest), encoding="utf8")
        subprocess.run([sys.executable, "-B", TOOLS / "build.py", project, library / (name + ".p4mod"),
                        "--host", host, "--key", key, "--clang", clang], check=True, timeout=60)
        trust[name] = public

    package(JS, PROVIDER, provides={API: dict(version="1.0.0",
            structured=dict(score=dict(SCORE, state=STATE), bonus=SCORE))})
    package(WASM, WASM_SOURCE, provides={API: dict(version="1.2.0", structured=dict(score=SCORE, bonus=SCORE))})
    package(LAYER, LAYER_SOURCE, requires=dict(interfaces={API: "^1.0.0"}),
            provides={"probe.consumer": dict(version="1.0.0", structured={"relay": SCORE})},
            hooks=[dict(target=target(method), fingerprint=fingerprint(method), phase=phase, handler=fn)
                   for method, phase, fn in [("score", "before", "pre"), ("score", "around", "wrap"),
                                             ("score", "after", "post"), ("bonus", "replace", "instead")]])
    trust_file = tmp / "trust.json"
    trust_file.write_text(json.dumps(trust), encoding="utf8")
    return library, trust_file


def scenarios():
    steps = []

    def emit(command, **expected):
        steps.append((command, expected))

    def activate(tag, provider, decorated=True, error=None):
        profile = dict(base="pal4.base", enabled=[JS, WASM] + ([LAYER] if decorated else []),
                       providers={API: provider})
        emit(dict(op="activate", request=tag, profile=profile), error=error)

    def call(n, result=None, *, api=API, handler="score", version="^1.0.0", fallback=False, **expected):
        cmd = dict(op="service.json", api=api, handler=handler, value=dict(n=n), fallback=fallback)
        if version is not None:
            cmd["version"] = version
        if result is not None:
            expected["result"] = dict(zip(["x", "source", "seen"], result))
        emit(cmd, **expected)

    activate("plain", JS, False)
    call(1, (2, "ts:1", 1))
    call(2, handler="score", version=None, error="request.invalid")
    call(2, version="^2.0.0", error="service.unavailable")
    call(2**31, error="service.input")
    emit(dict(op="service.json", api=API, handler="score", version="^1.0.0", value={"n": 1, "tags": [7]}),
         error="service.input")
    emit(dict(op="service.json", api=API, handler="score", version="^1.0.0", value={"n": 1, "typo": 0}),
         error="service.input")
    call(-9, error="service.output")
    call(-8, error="service.state")
    call(-7, error="GUEST_CALL")
    call(2, (4, "ts:5", 2))
    activate("decorated", JS)
    emit(dict(op="service.describe", api=API, handler="score"), provider=JS, fingerprint=fingerprint("score"))
    call(3, (14, "ts:1", 3), api="probe.consumer", handler="relay")
    call(4, (28, "substitute", 0), handler="bonus")
    call(50, (54, "ts:2", 4), fallback=True, fallbackStage="direct")
    call(60, (66, "ts:3", 5), fallback=True, fallbackStage="retained")
    call(70, error="service.next")
    call(80, error="service.output")
    call(1, (15, "ts:6", 6))
    call(-10, error="service.output", fallback=True)
    call(1, (16, "ts:8", 7))
    activate("invalid", "probe.missing", error="provider.choice")
    call(1, (17, "ts:9", 8))
    activate("detached", JS, False)
    call(1, (10, "ts:1", 9))
    call(1, (101, "ts", 0), handler="bonus")
    activate("wasm", WASM)
    call(2, (10, "wasm", 0), provider=WASM)
    call(1, (9, "wasm", 0), api="probe.consumer", handler="relay")
    call(8, error="GUEST_CALL", fallback=True)
    activate("restored", JS, False)
    call(1, (2, "ts:1", 1))
    return steps


def exercise(host, library, trust):
    steps = scenarios()
    lines = "".join(json.dumps(cmd) + "\n" for cmd, _ in steps)
    run = subprocess.run([host, "session", library, trust], input=lines.encode(), capture_output=True,
                         timeout=60, check=True)
    verify(run.stdout)


def verify(transcript):
    steps = scenarios()
    ready, *answers = map(json.loads, transcript.splitlines())
    if ready.get("data") != {"protocol": 1} or len(answers) != len(steps):
        raise RuntimeError("invalid host session")
    generation = 0
    for index, ((cmd, expected), reply) in enumerate(zip(steps, answers), 1):
        error = expected.pop("error", None)
        if error:
            if reply.get("error", {}).get("code") != error:
                raise RuntimeError((index, cmd, error, reply))
            continue
        generation += cmd["op"] == "activate"
        actual = reply.get("data", {})
        if actual.get("generation") != generation or any(actual.get(k) != v for k, v in expected.items()):
            raise RuntimeError((index, cmd, generation, expected, reply))
    print(f"PASS {len(steps)} signed service requests: {generation} generations, version, schema, "
          "TS/Wasm rebind, next/replace, no replay, state retention, rollback")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for label in ("host", "clang", "fixture"):
        parser.add_argument(label, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        host = args.host.resolve()
        exercise(host, *sign(host, args.clang.resolve(), args.fixture.resolve() / "active", Path(temp)))
