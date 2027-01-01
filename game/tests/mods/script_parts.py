"""No compiler by default. Pass --host and --clang to opt into the real signed pipeline."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from fixtures import TOOLS, author, unpack

ENTRY = "src/main.ts"
A = "src/math.ts"
B = "src/sub/add.ts"
PROJECT = TOOLS / "combat/pal4.base"
options = argparse.Namespace(official=None, host=None, clang=None, key=None)


class Parts(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.temp = Path(directory.name).resolve()
        self.project = self.temp / "project"
        (self.project / "src/sub").mkdir(parents=True)
        self.manifest = dict(format=1, role="base", id="probe.parts", version="1.0.0",
                             hostApi="^1.0.0", entry=ENTRY, scriptParts=[A, B], wasmSource="src/scale.c")
        self.ts = b"function init():number{return 0;}\r\nfunction probe(x:number):number{return transform(x);}"
        (self.project / ENTRY).write_bytes(self.ts)
        (self.project / A).write_bytes(
            b'function transform(x:number):number{return modWasm("amplify", add(x));}\r\n')
        (self.project / B).write_bytes(
            b"\xef\xbb\xbf// Source: src/not-a-real-input.ts\nfunction add(x:number):number{return x+1;}")
        (self.project / "src/scale.c").write_bytes(
            b"static int factor(int n){return n*3;}\nint amplify(int n){return factor(n);}\n")

    def link(self, manifest=None):
        data = dict(self.manifest if manifest is None else manifest)
        files = {ENTRY: author.source(self.project, ENTRY)}
        origins = []
        root = author.source_project(self.project, data, files, self.temp, origins)
        return root, data, files, origins

    def test_no_parts_is_a_noop(self):
        manifest = dict(self.manifest)
        del manifest["scriptParts"]
        root, actual, files, origins = self.link(manifest)
        self.assertEqual((root, actual, files, origins), (self.project, manifest, {ENTRY: self.ts}, []))

    def test_omitted_entry_wrong_types_and_limits(self):
        for parts in ([], 42, [None], "src/math.ts", {}, ["src/math.ts"] * 129):
            with self.subTest(parts=str(parts)[:35]), self.assertRaises(ValueError):
                self.link(dict(self.manifest, scriptParts=parts))
        for entry in (None, False, [], "src/a.js", "src/missing.ts", "src/../../outside.ts"):
            manifest = dict(self.manifest)
            if entry is None:
                del manifest["entry"]
            else:
                manifest["entry"] = entry
            with self.subTest(entry=entry), self.assertRaises(ValueError):
                self.link(manifest)
        with patch.object(author, "MAX_ARCHIVE_BYTES", len(self.ts) + 10):
            with self.assertRaisesRegex(ValueError, "Combined source"):
                self.link()
        self.assertFalse((self.temp / "source").exists())

    def test_names_are_portable_even_when_not_archived(self):
        paths = ["src/../escape.ts", "src/./file.ts", "src/.hidden.ts", "../src/test.ts", "/src/file.ts",
                 "src/C:/x.ts", "src/path\\evil.ts", "src/a.ts:stream.ts", "src/a\n.ts", "src/trailing./ok.ts",
                 "src//bad.ts", "src/con.ts", "src/aUx.foo.ts", "src/COM1/file.ts", "src/lPt9.ts",
                 "src/abc\u0000.ts", "src/动画.ts", "src/" + "a" * 98 + ".ts", "src/" + "a/" * 120 + "b.ts"]
        for path in paths:
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "Invalid member"):
                author.member_name(path)
        for path in ("content/a.ts", "src/f.c", "src/x.TS", "src/no.ts", *paths):
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.link(dict(self.manifest, scriptParts=[path]))
        self.assertFalse((self.temp / "source").exists())

    def test_duplicate_entry_fragment_and_aliases(self):
        for parts in ([ENTRY], ["src/MAIN.ts"], [A, A], [A, "src/Math.ts"]):
            with self.subTest(parts=parts), self.assertRaisesRegex(ValueError, "duplicate"):
                self.link(dict(self.manifest, scriptParts=parts))
        alias = self.project / "src/alias.ts"
        try:
            alias.hardlink_to(self.project / A)
        except OSError as exc:
            self.skipTest(str(exc))
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            self.link(dict(self.manifest, scriptParts=[A, "src/alias.ts"]))

    def test_link_is_not_a_source(self):
        alias = self.project / "src/alias.ts"
        try:
            alias.symlink_to(self.project / A)
        except OSError as exc:
            self.skipTest(str(exc))
        with self.assertRaisesRegex(ValueError, "Links"):
            self.link(dict(self.manifest, scriptParts=["src/alias.ts"]))

    def test_bad_utf8_rejected_before_emitting(self):
        for name in (ENTRY, B):
            path = self.project / name
            old = path.read_bytes()
            path.write_bytes(b"\xff")
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                self.link()
            path.write_bytes(old)
        self.assertFalse((self.temp / "source").exists())

    def test_coordinates_are_from_join_offsets_not_comments(self):
        (self.project / ENTRY).write_bytes(self.ts + b"\r")
        (self.project / A).write_bytes("a\r\nb\u2028c\u2029d\r".encode())
        root, manifest, files, origins = self.link()
        self.assertNotIn("scriptParts", manifest)
        text = files[ENTRY].decode()
        self.assertEqual(text, (self.ts.decode() + "\r\n;\n// Source: " + A + "\na\r\nb\u2028c\u2029d\r"
                                "\n\n;\n// Source: " + B + "\n// Source: src/not-a-real-input.ts\n"
                                "function add(x:number):number{return x+1;}\n"))
        self.assertEqual((root / ENTRY).read_bytes(), files[ENTRY])
        self.assertEqual(json.loads((root / "mod.json").read_bytes()), manifest)
        lines = re.split(r"\r\n|[\r\n\u2028\u2029]", text)
        line = lines.index("function add(x:number):number{return x+1;}") + 1
        diagnostics = dict(code="TS_DIAGNOSTIC", details=[
            dict(source=ENTRY, line=1), dict(source=ENTRY, line=line, code=2322),
            dict(source=ENTRY, line=lines.index("d")+1), dict(line=2)])
        details = author.remap_diagnostics(diagnostics, origins)["details"]
        self.assertEqual(details[0], dict(source=ENTRY, line=1))
        self.assertEqual(details[1], dict(source=B, line=2, code=2322, mergedSource=ENTRY, mergedLine=line))
        self.assertEqual((details[2]["source"], details[2]["line"]), (A, 4))
        self.assertEqual(details[3], dict(line=2))

    def test_official_signed_sources(self):
        if options.official is None:
            self.skipTest("optional --official <reference.p4mod>")
        reference = unpack(options.official)
        project = PROJECT.resolve()
        manifest = json.loads(author.source(project, "mod.json"))
        entry = manifest["entry"]
        files = {entry: author.source(project, entry)}
        origins = []
        author.source_project(project, manifest, files, self.temp, origins)
        self.assertEqual(files[entry], reference[entry])
        self.assertEqual(reference[manifest["wasmSource"]], author.source(project, manifest["wasmSource"]))
        for resource in manifest["resources"].values():
            self.assertEqual(reference[resource], author.source(project, resource))
        archived = json.loads(reference["mod.json"])
        manifest.update(wasm="dist/module.wasm", functions=archived["functions"])
        self.assertEqual(author.encode(manifest), reference["mod.json"])
        self.assertEqual(reference[manifest["wasm"]][:4], b"\0asm")
        mapping = json.loads(reference["dist/main.js.map"])
        self.assertEqual(mapping["sources"], ["../" + entry])
        self.assertEqual(mapping["sourcesContent"], [files[entry].decode()])
        self.assertTrue(mapping["mappings"])
        print("reference merged SHA256", hashlib.sha256(files[entry]).hexdigest(), origins)

    def test_real_diagnostics_and_mixed_wasm(self):
        if options.host is None:
            self.skipTest("optional --host <pal4_mod> --clang <wasm clang>")
        key = self.temp / "fixture.pem"
        signer = subprocess.check_output(["node", TOOLS / "sign.cjs", "keygen", key]).decode().strip()
        trust = self.temp / "trust.json"
        trust.write_bytes(author.encode({"probe.parts": signer}))
        library = self.temp / "library"
        library.mkdir()
        package = library / "probe.parts.p4mod"
        cmd = [sys.executable, "-B", TOOLS / "build.py", self.project, package, "--host", options.host,
               "--key", key, "--clang", options.clang]
        (self.project / "mod.json").write_bytes(author.encode(self.manifest))
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, timeout=120)
        payload = unpack(package)
        signed = package.read_bytes()
        self.assertNotIn(A, payload)
        self.assertNotIn(B, payload)
        manifest = json.loads(payload["mod.json"])
        self.assertNotIn("scriptParts", manifest)
        mapping = json.loads(payload["dist/main.js.map"])
        self.assertEqual(mapping["sources"], ["../" + ENTRY])
        self.assertEqual(mapping["sourcesContent"], [payload[ENTRY].decode()])
        self.assertTrue(mapping["mappings"])
        self.assertEqual(payload["dist/module.wasm"][:4], b"\0asm")
        catalog = {fn["name"]: fn for fn in manifest["functions"]}
        self.assertEqual(catalog["add"]["key"], "probe.parts/main::add(i32)->i32")
        self.assertEqual(catalog["factor"]["language"], "wasm")
        for name, fn in catalog.items():
            line = payload[fn["source"]].decode().splitlines()[fn["line"]-1]
            self.assertIn(name + "(", line)
        steps = [dict(op="activate", request="start", profile={"base": "probe.parts", "enabled": []}),
                 dict(op="call", id="probe.parts", function="probe", value=4)]
        proc = subprocess.run([options.host, "session", library, trust], check=True,
                              input=b"".join(author.encode(step)+b"\n" for step in steps),
                              capture_output=True, timeout=60)
        replies = list(map(json.loads, proc.stdout.splitlines()))
        self.assertTrue(all(item["ok"] for item in replies), replies)
        self.assertEqual(replies[-1]["data"]["result"], 15)
        (self.project / B).write_bytes(b'\xef\xbb\xbf// Source: src/fake.ts\r\n'
                                       b'function add(x:number):number{return "incorrect";}\n')
        broken = subprocess.run(cmd, capture_output=True, timeout=120)
        self.assertNotEqual(broken.returncode, 0)
        error = json.loads(broken.stderr)["error"]
        self.assertEqual(error["code"], "TS_DIAGNOSTIC", error)
        self.assertTrue(any(row.get("source") == B and row.get("line") == 2 and row.get("mergedSource") == ENTRY
                            and row.get("mergedLine") == catalog["add"]["line"] for row in error["details"]), error)
        self.assertEqual(package.read_bytes(), signed, "diagnostics must not replace a valid signed output")
        if options.official:
            # Test the whole reproducible payload without requiring access to
            # the original signing key. With --key, compare the signature too.
            rebuilt = self.temp / "official.p4mod"
            subprocess.run([sys.executable, "-B", TOOLS / "build.py", PROJECT, rebuilt, "--host", options.host,
                            "--key", options.key or key, "--clang", options.clang],
                           check=True, stdout=subprocess.DEVNULL, timeout=120)
            candidate, reference = rebuilt.read_bytes(), options.official.read_bytes()
            if not options.key:
                candidate, reference = candidate[:-64], reference[:-64]
            self.assertEqual(hashlib.sha256(candidate).digest(), hashlib.sha256(reference).digest())
            print("official identical", "including signature" if options.key else "except signature")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for opt in ("official", "host", "clang", "key"):
        parser.add_argument("--" + opt, type=Path)
    options = parser.parse_args()
    if bool(options.host) != bool(options.clang) or (options.key and not (options.host and options.official)):
        parser.error("use --host and --clang together; --key requires them and --official")
    unittest.main(argv=[sys.argv[0]], verbosity=2)
