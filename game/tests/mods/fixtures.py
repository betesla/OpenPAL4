"""Build signed, isolated inputs once. Both target systems consume these exact files."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

TOOLS = Path(__file__).resolve().parents[3] / "tools/mods"
EXAMPLES = TOOLS / "examples"
sys.path.insert(0, str(TOOLS))
import build as author


def check(condition, reason):
    if not condition:
        raise ValueError(reason)


def unpack(path):
    buf = path.read_bytes()
    entries = {}
    pos = 12
    for _ in range(struct.unpack_from("<I", buf, 8)[0]):
        n, length = struct.unpack_from("<II", buf, pos)
        pos += 8
        key = buf[pos:pos+n].decode()
        pos += n
        entries[key] = buf[pos:pos+length]
        pos += length
    check(pos == len(buf)-64, "framing")
    return entries


def build_invoke_cases(work, root, compile_project):
    """Compile source variants, never patch emitted JavaScript or Wasm for these tests."""
    dest = root / "invoke"
    dest.mkdir()
    programs = {
        "demo.a": """
function recurse(n: number): number {
    return n <= 0 ? 1 : n + recurse(n - 1);
}
function nested(seed: number): number {
    const offset = seed * 2;
    function inner(x: number): number { return offset - x * 3; }
    const ref = inner;
    const arrow = (x: number): number => ref(x * 2) + seed;
    const alias = arrow;
    return alias(seed + 1);
}
""",
        "demo.d": """
function decrease(x: number): number { return x > 0 ? x - 1 : 0; }
function wrap(x: number): number { return modNext(x + 1) + 4; }
""",
    }
    hooks = [
        ("main::recurse", "before", "decrease"),
        ("main::nested", "before", "boost"),
        ("main::nested.arrow", "before", "boost"),
        ("main::nested.inner", "before", "boost"),
        ("math::scale", "before", "boost"),
        ("math::scale", "around", "wrap"),
    ]
    digests = {}
    for mod, source in programs.items():
        project = work / ("invoke-" + mod)
        shutil.copytree(EXAMPLES / mod, project)
        entry = project / "src/main.ts"
        entry.write_bytes(entry.read_bytes() + source.encode())
        if mod == "demo.d":
            path = project / "mod.json"
            meta = json.loads(path.read_bytes())
            meta["hooks"] = [dict(target=f"demo.a/{key}(i32)->i32", phase=phase, handler=handler)
                             for key, phase, handler in hooks]
            path.write_bytes(author.encode(meta))
        path = dest / (mod + ".p4mod")
        report = compile_project(project, path, work / ("sdk-" + mod))
        digests[mod] = report["digest"]
        if mod == "demo.a":
            functions = {fn["key"]: fn["language"] for fn in report["functions"]}
            for key, _, _ in hooks:
                check(functions.get(f"demo.a/{key}(i32)->i32") ==
                      ("wasm" if key.startswith("math::") else "ts"), ("missing invocation site", key))
            files = unpack(path)
            check(b"modInvoke(" in files["dist/main.js"] and b"invoke" in files["dist/module.wasm"],
                  "missing pre-body bridges")
    (dest / "digests.json").write_bytes(author.encode(digests))


def create(host, root, clang, key=None):
    root.mkdir(parents=True, exist_ok=False)
    library = root / "library"
    library.mkdir()
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        work = Path(tmp)
        if key is None:
            key = work / "test.pem"
            author.sign("keygen", key)
        public = author.sign("public", key).decode().strip()
        trust = {}
        reports = {}

        def compile_project(project, dest, sdk, failure=None):
            cmd = [sys.executable, "-B", TOOLS / "build.py", project, dest, "--host", host,
                   "--key", key, "--sdk", sdk, "--clang", clang]
            run = subprocess.run(cmd, capture_output=True, timeout=90)
            if failure:
                check(run.returncode and json.loads(run.stderr)["error"]["code"] == failure,
                      (run.stdout, run.stderr))
                return
            check(run.returncode == 0, run.stderr)
            return json.loads(run.stdout)["data"]

        # This session uses a fixed six-package graph, including the alternate
        # provider. Other samples (e.g. lighting) have independent IDs and profiles.
        for mod in ("demo.a", "demo.art", "demo.b", "demo.c", "demo.d", "pal4.base"):
            project = EXAMPLES / mod
            report = compile_project(project, library / (mod+".p4mod"), root / "sdk" / mod)
            check(report["id"] == mod and report["publicKey"] == public, "identity")
            reports[mod] = report
            trust[mod] = public
        # Recompile from a different filesystem root and reversed author object order.
        duplicate = work / "copy"
        shutil.copytree(EXAMPLES / "demo.a", duplicate)
        meta = json.loads((duplicate / "mod.json").read_bytes())
        (duplicate / "mod.json").write_text(json.dumps(dict(reversed(meta.items()))), encoding="utf8")
        other = work / "repacked.p4mod"
        compile_project(duplicate, other, work / "hints")
        expected = (library / "demo.a.p4mod").read_bytes()
        check(other.read_bytes() == expected, "non-reproducible project build")
        files = unpack(other)
        source_map = json.loads(files["dist/main.js.map"])
        check(source_map["sources"] == ["../src/main.ts"] and source_map["mappings"] and
              b"import_name(\"after\")" in files["sdk/pal4.h"] and
              b"PAL4_WASM_scale 3" in files["sdk/pal4.h"], "SDK or source mapping")
        check(all(bytes(str(work), "utf8") not in f for f in files.values()), "machine path in package")

        # Build failures must leave the previous output untouched.
        for field, value in [("entry", ""), ("resources", {"ui/title": "../outside"})]:
            (duplicate / "mod.json").write_bytes(author.encode({**meta, field: value}))
            compile_project(duplicate, other, work / "hints", "build.invalid")
        (duplicate / "mod.json").write_bytes(author.encode(meta))
        for src, code in [
            ('function init(): number {return "wrong";}', "TS_DIAGNOSTIC"),
            ('function other(): number {return 0;}', "COMPILER_ERROR"),
            ('export function init(): number {return 0;}', "COMPILER_ERROR"),
            ('/// <reference path="../foreign.ts"/>\nfunction init(): number {return 0;}', "COMPILER_ERROR"),
        ]:
            (duplicate / "src/main.ts").write_text(src, encoding="utf8")
            compile_project(duplicate, other, work / "hints", code)
        check(other.read_bytes() == expected, "failure published a package")
        build_invoke_cases(work, root, compile_project)

        # Intentionally non-production envelopes for candidate rejection tests.
        d = unpack(library / "demo.d.p4mod")
        original = json.loads(d["mod.json"])
        broken = root / "variants"
        broken.mkdir()

        def variant(name, manifest, edits=None):
            data = {**d, "mod.json": author.encode(manifest), **(edits or {})}
            (broken / name).write_bytes(author.archive(data, key))

        for name, body in [
            ("init", b'\n;throw Error("intentional failure");'),
            ("budget", b'\n;while (true) {}'),
            ("fraction", b'\n;init = function(){return 2.5;};'),
        ]:
            variant(name, original, {"dist/main.js": d["dist/main.js"] + body})
        for name, edit in [("signature", {"target": "demo.a/math::scale(i64)->i32"}),
                           ("fingerprint", {"fingerprint":"a"*64}),
                           ("handler", {"handler":"ghost"})]:
            m = deepcopy(original)
            m["hooks"][0].update(edit)
            variant(name, m)
        m = deepcopy(original)
        first, second = m["hooks"]
        second.update(target=first["target"], before=["demo.d/boost"])
        first["before"] = ["demo.d/extra"]
        variant("cycle", m)
        variant("unsafe", original, {"../outside":b"data"})
        variant("alias", original, {"SRC/main.ts":b"alias"})
        variant("missing", {**original, "resources":{"hud/missing":"content/not-found"}})
        # Re-sign multi-provider revisions to check explicit dispatch and ambiguity.
        for mod in ("demo.a", "demo.b", "demo.c"):
            payload = unpack(library / (mod + ".p4mod"))
            desc = json.loads(payload["mod.json"])
            if mod == "demo.c":
                payload["dist/main.js"] += (
                    b'\nfunction total(n) { return modService("demo.rules","power",n,"demo.a")'
                    b' + modService("demo.rules","power",n,"demo.b"); }\n')
            else:
                desc["provides"]["demo.rules"]["multi"] = True
                payload["mod.json"] = author.encode(desc)
            (broken / mod).write_bytes(author.archive(payload,key))
        # Pure asset world proves that discovery, locking and activation require no VM.
        art = unpack(library / "demo.art.p4mod")
        desc = json.loads(art["mod.json"])
        desc.update(id="other.world", role="base")
        art["mod.json"] = author.encode(desc)
        (broken / "world").write_bytes(author.archive(art, key))
        trust["other.world"] = public
        (root / "trust.json").write_bytes(author.encode(trust))
        (root / "builds.json").write_bytes(author.encode(reports))
        shutil.copyfile(EXAMPLES / "profile.json", root / "profile.json")
    print("Six portable packages, SDK and negative controls verified:", root)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("host", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--clang", default="clang")
    parser.add_argument("--key", type=Path)
    args = parser.parse_args()
    create(args.host.resolve(), args.output.resolve(), args.clang, args.key)
