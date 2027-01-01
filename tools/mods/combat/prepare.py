"""Build one signed, portable S2 profile and the opt-in attack regression inputs."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import build as author

TS = "pal4.base/physical::physical.magnitude(f32)->f32"
WASM = "pal4.base/f32::absolute_bits(i32)->i32"


def profile(*enabled):
    return {"base": "pal4.base", "enabled": list(enabled)}


def power(percent):
    return dict(profile("demo.power"), settings={"demo.power": {"percent": percent}})


def write(path, obj):
    path.write_text(json.dumps(obj, indent=2) + "\n", encoding="utf-8")


def prepare(host, clang, root, key):
    root.mkdir(parents=True, exist_ok=False)
    library = root / "library"
    trust = {}
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        work = Path(tmp)
        if key is None:
            key = work / "local.pem"
            author.sign("keygen", key)

        def package(path):
            name = path.name
            result = subprocess.run([sys.executable, "-B", HERE.parent / "build.py", path,
                                     library / (name + ".p4mod"), "--key", key, "--host", host,
                                     "--sdk", root / "sdk" / name, "--clang", clang],
                                    stdout=subprocess.PIPE, check=True)
            report = json.loads(result.stdout)["data"]
            trust[name] = report["publicKey"]
            print(name, report["digest"], flush=True)

        for name in ("pal4.base", "demo.power", "demo.cap"):
            package(HERE / name)

        def extension(name, target, handlers, source, language="ts"):
            project = work / name
            (project / "src").mkdir(parents=True)
            path = "src/test." + language
            manifest = {"format": 1, "id": name, "version": "1.0.0", "hostApi": "^1.0.0",
                        "role": "extension", "requires": {"packages": {"pal4.base": "^1.0.0"}},
                        "hooks": [dict(target=target, phase=p, handler=h) for p, h in handlers]}
            manifest["entry" if language == "ts" else "wasmSource"] = path
            (project / path).write_text(source, encoding="utf-8")
            write(project / "mod.json", manifest)
            package(project)

        # Cross the language boundary in both directions. Use integer additions
        # on the i32 bit pattern only in this controlled trace probe.
        common = [("before", "pre"), ("around", "wrap"), ("after", "post")]
        extension("test.ts", WASM, common, """
function init(): number { return 0; }
function pre(x: number): number { return x + 1; }
function wrap(x: number): number { return modNext(x + 2) + 4; }
function post(x: number): number { return x + 8; }
""")
        extension("test.wasm", TS, common, """
typedef union { float f; int i; } Bits;
int init(void) { return 0; }
int pre(int x) { Bits b = {.i=x}; b.f += 1; return b.i; }
int wrap(int x) {
    Bits b = {.i=x}; b.f += 2; b.i = pal4_next(b.i); b.f += 4; return b.i;
}
int post(int x) { Bits b = {.i=x}; b.f += 8; return b.i; }
""", "c")
        extension("test.replace", TS, [("replace", "fixed")], """
int init(void) { return 0; }
int fixed(int x) { return 0x42280000; } // 42.0f
""", "c")
        extension("test.alt", TS, [("replace", "other")], """
function init(): number { return 0; }
// @pal4-f32
function other(x: number): number { return 23; }
""")
        for name, phase, body in [("inner", "replace", "0x42280000"),
                                  ("stop", "around", "0x42280000"),
                                  ("twice", "around", "modNext(x) + modNext(x)")]:
            extension("test." + name, WASM, [(phase, "applyHook")],
                      "function init(): number { return 0; }\n"
                      "function applyHook(x: number): number { return " + body + "; }\n")

    write(root / "trust.json", trust)
    write(root / "profile.json", profile())
    write(root / "steps.json", [
        [{"id": "broken", "profile": profile("test.replace", "test.alt")},
         {"id": "plus20", "profile": power(20)}],
        [{"id": "plus50", "profile": power(50)}]])
    for name, order in (("cap-last", ["demo.power/boost", "demo.cap/limit"]),
                        ("power-last", ["demo.cap/limit", "demo.power/boost"])):
        write(root / (name + ".json"), dict(profile("demo.power", "demo.cap"),
                                               hookOrder={TS: {"after": order}}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--clang", type=Path, required=True)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--key", type=Path)
    args = parser.parse_args()
    prepare(args.host.resolve(), args.clang.resolve(), args.root.resolve(), args.key)
