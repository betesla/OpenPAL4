"""Input and preservation checks, with no ADB connection or player launches."""

import argparse
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase, main
from xml.etree.ElementTree import Element

from android import bounds, preserve
from baseline import BASE, digest, save, versions


def package(root, version, key="pinned"):
    lib = root / "library"
    lib.mkdir(parents=True, exist_ok=True)
    pack = lib / (BASE + ".p4mod")
    pack.write_bytes(version.encode("ascii"))
    save(root / "profile.lock", {"packages": {BASE: {"version": version, "digest": digest(pack)}}})
    save(root / "trust.json", {BASE: key})
    return pack


class Guards(TestCase):
    def test_versions(self):
        with TemporaryDirectory() as d:
            args = argparse.Namespace(old=Path(d) / "old", new=Path(d) / "new")
            package(args.old, "1.9.0")
            for v, k in [("1.9.0", "pinned"), ("1.8.0", "pinned"), ("1.10.0", "other")]:
                package(args.new, v, k)
                with self.assertRaises(RuntimeError):
                    versions(args)
            target = package(args.new, "1.10.0")
            self.assertEqual(versions(args)[1]["version"], "1.10.0")
            target.write_bytes(b"different")
            with self.assertRaises(RuntimeError):
                versions(args)

    def test_upgrade(self):
        same = {k: "original" for k in ("signer", "profile", "others", "saves", "live")}
        before = dict(
            same, identity=dict(serial="lab", avd="avd", package="private", marker="original", apk="old")
        )
        after = dict(before, identity=dict(before["identity"], apk="new"))
        preserve(before, after)
        for key in same:
            with self.subTest(key=key), self.assertRaises(RuntimeError):
                preserve(before, dict(after, **{key: "changed"}))
        for key in ("avd", "marker", "package", "serial"):
            with self.subTest(key=key), self.assertRaises(RuntimeError):
                preserve(before, dict(after, identity=dict(after["identity"], **{key: "changed"})))

    def test_bounds(self):
        self.assertEqual(bounds(Element("node", bounds="[13,25][37,80]")), (13, 25, 37, 80))
        for text in ("[-3,2][33,4]", "bad", "[17,20][16,18]", "[10,0][10,1]"):
            with self.assertRaises(RuntimeError):
                bounds(Element("node", bounds=text))


if __name__ == "__main__":
    main()
