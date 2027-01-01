"""Packaging regressions: a declaration refresh must not republish the work."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from stabilize import preserve, version, editions, streams


class PayloadTests(unittest.TestCase):
    """Synthetic bytes exercise the diff only. CLI tests use signed releases."""

    def compare(self, extra, *, old=None):
        original = {"mod.json": b"{}", "content/x": b"first", "sdk/pal4.h": b"v1",
                    "sdk/pal4.d.ts": b"old"}
        if old:
            original.update(old)

        def create(root, name, files):
            path = Path(root) / name
            with path.open("xb") as f:
                f.write(b"P4MOD1\r\n" + struct.pack("<I", len(files)))
                for key, value in sorted(files.items()):
                    f.write(struct.pack("<II", len(key), len(value)) + key.encode("ascii") + value)
                f.write(bytes(64))
            return path

        with tempfile.TemporaryDirectory() as folder:
            return preserve(create(folder, "a", original), create(folder, "b", {**original, **extra}))

    def test_sdk_only(self):
        self.assertTrue(self.compare({"sdk/pal4.h": b"v2", "sdk/pal4.d.ts": b"new"}))

    def test_implementation_names_are_not_silenced(self):
        for path in ("sdk/not-generated.h", "src/main.ts", "dist/module.wasm", "sdk/pal4.h.backup",
                     "content/x", "mod.json"):
            with self.subTest(member=path):
                self.assertFalse(self.compare({path: b"changed"}, old={path: b"old"}))

    def test_cannot_ignore_extra_files(self):
        self.assertFalse(self.compare({"z": b""}))

    def test_update_is_explicit(self):
        old = dict(host="a", entries={"a": 1, "b": 2})
        delta = dict(host="a", entries={"b": 3})
        self.assertEqual(editions(old, delta, ["b"]), ({"a": 1, "b": 3}, {"a"}))
        for args in [None, ["a"], ["a", "b"], ["b", "b"]]:
            with self.subTest(replace=args), self.assertRaises(ValueError):
                editions(old, delta, args)
        with self.assertRaises(ValueError):
            editions(old, dict(delta, host="other"), ["b"])
        with self.assertRaises(ValueError):
            editions(old, dict(delta, entries={"c": 3}), ["c"])
        self.assertEqual(old["entries"], {"a": 1, "b": 2})

    def test_streams_use_only_current_descriptors(self):
        from unittest.mock import patch
        manifest = dict(resources={"stream/take": "current", "data": "old"})
        block = "b" * 64
        for raw in [b'{"chunks":["../bad"]}', b'{"chunks":0}']:
            with patch("stabilize.payload", return_value=[("current", raw)]), self.assertRaises(ValueError):
                streams(None, manifest)
        with patch("stabilize.payload", return_value=[]), self.assertRaises(ValueError):
            streams(None, manifest)
        current = ('{"chunks":["%s","%s"]}' % (block, block)).encode()
        with patch("stabilize.payload", return_value=[("old", b"not JSON"), ("current", current)]):
            self.assertEqual(streams(None, manifest), {block})

    def test_numeric_edition(self):
        self.assertLess(version("0.1.9"), version("0.1.10"))
        with self.assertRaises(ValueError):
            version("1.01.2")


if __name__ == "__main__":
    unittest.main()
