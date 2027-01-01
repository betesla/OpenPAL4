"""Offline negative cases. No authors' media, no private key and no signature generation."""
from pathlib import Path
import sys
import tempfile
import unittest
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cryptography.exceptions import InvalidSignature
from converters import voice_source as v
from converters.sound_bank import source


class SourceTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        registry = v.document(v.REGISTER.read_bytes())
        self.key = registry["entries"]["dbqw.cam_follow"]["sourceKey"]

    def archive(self, extra=None):
        path = self.root / "source.zip"
        with ZipFile(path, "w") as out:
            out.writestr("mod.json", b"{}")
            out.writestr("mod.sig", bytes(64))
            if extra:
                out.writestr(extra, b"")
        return path, dict(unverified=True, sourceKey=self.key, size=path.stat().st_size)

    def test_metadata(self):
        for bad in ("../x", "x/./b", "x//a", "/x", "d:/name", "n\\m", "a /b", "b\x00x"):
            with self.assertRaises(ValueError):
                v.safe_name(bad)
        with self.assertRaises(ValueError):
            v.document(b'{"id":0,"id":1}')
        (self.root / "catalog.json").write_bytes(b"{}")
        with self.assertRaisesRegex(ValueError, "pin mismatch"):
            v.listing(self.root, v.SOUND)

    def test_archive_is_not_a_feed(self):
        path, row = self.archive()
        for name in (v.NPC, v.SOUND):
            with self.assertRaises(InvalidSignature):
                list(v.members(path, name, row, {}))
        with self.assertRaisesRegex(ValueError, "signed update"):
            list(source(path, row))
        with self.assertRaisesRegex(ValueError, "release digest"):
            list(v.members(path, v.SOUND, dict(row, unverified=False, sha256="0"*64), {}))

    def test_malicious_members(self):
        for item in ("../x", "x:a", "MOD.SIG"):
            path, row = self.archive(item)
            with self.assertRaises(ValueError):
                list(v.members(path, v.NPC, row, {}))

    def test_bad_feed(self):
        name = v.NPC
        (self.root / (name + ".feed.json")).write_bytes(b"{}")
        (self.root / (name + ".feed.sig")).write_bytes(bytes(64))
        with self.assertRaises(InvalidSignature):
            v.release(self.root, name, dict(sourceKey=self.key))


if __name__ == "__main__":
    unittest.main()
