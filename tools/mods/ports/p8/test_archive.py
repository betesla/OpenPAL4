"""A new build may change inputs; it can never bless different archived bytes."""
import hashlib
import json
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest

import freeze


class ArchiveTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.source = self.root / "player"
        self.source.write_bytes(b"first build")
        folder = self.root / "archive"
        folder.mkdir()
        self.saved = folder / self.source.name
        self.saved.write_bytes(self.source.read_bytes())
        self.seal = folder / "seal.json"
        self.publish()
        self.args = SimpleNamespace(out=folder, seal_sha256=freeze.fingerprint(self.seal))

    def publish(self):
        item = dict(path=str(self.source), sha256=hashlib.sha256(self.saved.read_bytes()).hexdigest())
        self.seal.write_text(json.dumps(dict(files={self.saved.name: item}, native={})), encoding="utf8")

    def test_later_build(self):
        freeze.verify(self.args)
        self.source.write_bytes(b"next build")
        with self.assertRaisesRegex(ValueError, "changed after freeze"):
            freeze.verify(self.args)
        freeze.audit_archive(self.args)

    def test_tampered_copy(self):
        self.saved.write_bytes(b"edit")
        with self.assertRaisesRegex(ValueError, "archived artifact"):
            freeze.audit_archive(self.args)

    def test_new_receipt(self):
        self.saved.write_bytes(b"edit")
        self.publish()
        with self.assertRaisesRegex(ValueError, "archive receipt"):
            freeze.audit_archive(self.args)


if __name__ == "__main__":
    unittest.main()
