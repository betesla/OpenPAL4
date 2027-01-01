"""Author-side consolidation is lossless or fails before publication."""
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
import zlib

from compact import merge, read, write


class Compact(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        parent = Path(temp.name)
        self.out = parent / "out"
        self.roots = [parent / name for name in ("first", "second")]
        work = dict(id="example.work", name="Collection", members=["first", "second"],
                    families=["actors/first/", "actors/second/"])
        self.raw = b"sample" * 1000
        for level, root in enumerate(self.roots):
            (root / "content").mkdir(parents=True)
            body = struct.pack("<4sI", b"P4Z1", len(self.raw)) + zlib.compress(self.raw, level)
            (root / "content/item").write_bytes(body)
            write(root / "mod.json", dict(format=1, hostApi="^1.0.0", role="extension", version="1.0.0",
                  work=work, id=root.name, resources={"actors/"+root.name+"/x.png": "content/item"}))

    def test_distinct_encodings_one_blob(self):
        before = [(r / "mod.json").read_bytes() for r in self.roots]
        report = merge(self.roots, "merged", self.out)
        self.assertEqual((report["resourceCount"], report["uniqueFiles"]), (2, 1))
        result = read(self.out / "mod.json")
        self.assertEqual(result["work"]["members"], ["merged"])
        self.assertEqual(len(set(result["resources"].values())), 1)
        for value in result["resources"].values():
            self.assertEqual(zlib.decompress((self.out / value).read_bytes()[8:]), self.raw)
        self.assertEqual(before, [(r / "mod.json").read_bytes() for r in self.roots])

    def test_rejects_changed_semantics(self):
        manifest = self.roots[1] / "mod.json"
        original = read(manifest)
        for change in (dict(entry="code.js"), dict(version="2.0.0"), dict(resources={"vfs/data": "content/item"}),
                       dict(resources={"actors/first/x.png": "content/item"}),
                       dict(resources={"actors/second/x.png": "content/../mod.json"})):
            write(manifest, {**original, **change})
            with self.subTest(change=change), self.assertRaises(ValueError):
                merge(self.roots, "merged", self.out)
        with self.assertRaises(ValueError):
            merge(self.roots[:1], "merged", self.out)
        self.assertFalse(self.out.exists())

    def test_trailing_and_false_length(self):
        payload = self.roots[1] / "content/item"
        original = payload.read_bytes()
        for body in (original + b"x", original[:4] + (1).to_bytes(4, "little") + original[8:]):
            payload.write_bytes(body)
            with self.assertRaises(ValueError):
                merge(self.roots, "merged", self.out)


if __name__ == "__main__":
    unittest.main()
