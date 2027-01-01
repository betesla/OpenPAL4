"""Use PAL4_DOCUMENT_HOST for native signed fixtures; never opens a document."""
from pathlib import Path
import os
import struct
import subprocess
import tempfile
import unittest
import zipfile
from manager import Manager, ManagerError, digest, encoded

NAME = "sample.collection"
PREFIX = "docs/" + NAME + "/"
SIGN = Path(__file__).resolve().parents[1] / "sign.cjs"


@unittest.skipUnless(os.getenv("PAL4_DOCUMENT_HOST"), "native host not selected")
class DocumentExport(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.manager = Manager(self.root / "repo", os.environ["PAL4_DOCUMENT_HOST"])
        self.key = self.root / "key.pem"
        public = subprocess.check_output(["node", SIGN, "keygen", self.key]).decode().strip()
        self.manager.trust_package("tester", NAME, public)
        self.output = self.root / "out.zip"

    def install(self, edit=None):
        texts = {"a.txt": b"first\n", "b.txt": "原文".encode("gbk")}
        files = {"content/" + k: v for k, v in texts.items()}
        rows = [dict(resource=PREFIX+k, path="说明/"+k, title=k, size=len(b), sha256=digest(b))
                for k, b in texts.items()]
        if edit:
            edit(rows)
        files["content/index.json"] = encoded(dict(schema=1, id=NAME, files=rows))
        resources = {PREFIX+Path(k).name: k for k in files}
        files["mod.json"] = encoded(dict(id=NAME, format=1, role="extension", hostApi="^1.0.0",
                                         version="1.0.0", resources=resources))
        body = b"P4MOD1\r\n" + struct.pack("<I", len(files))
        for key, data in sorted(files.items()):
            body += struct.pack("<II", len(key), len(data)) + key.encode() + data
        path = self.root / (NAME + ".p4mod")
        path.write_bytes(body + subprocess.check_output(["node", SIGN, "sign", self.key], input=body))
        row = self.manager.install_batch([dict(author="tester", id=NAME, path=path)])[NAME]
        return row["sha256"]

    def test_signed_inactive(self):
        sha = self.install()
        state = self.manager._state()
        report = self.manager.export_documents(NAME, sha, self.output)
        self.assertEqual(report["files"], 2)
        with zipfile.ZipFile(self.output) as z:
            self.assertEqual(z.namelist(), ["说明/a.txt", "说明/b.txt"])
            self.assertEqual(z.read("说明/a.txt"), b"first\n")
            self.assertEqual(z.read("说明/b.txt"), "原文".encode("gbk"))
        with self.assertRaises(ValueError):
            self.manager.export_documents(NAME, sha, self.output)
        self.assertEqual(state, self.manager._state())

    def test_stale_or_swapped_archive(self):
        sha = self.install()
        with self.assertRaises(ManagerError):
            self.manager.export_documents(NAME, "0"*64, self.output)
        path = self.manager.root / "store" / (sha+".p4mod")
        path.write_bytes(path.read_bytes()[:-1])
        with self.assertRaises(ManagerError):
            self.manager.export_documents(NAME, sha, self.output)
        self.assertFalse(self.output.exists())

    def test_bad_signed_index(self):
        for change in ({"path": "../1.txt"}, {"path": "说明/A.TXT"}, {"path": "aux.txt"},
                       {"path": "tool.exe"}, {"sha256": "a"*64}, {"size": 0},
                       {"resource": "docs/other/a.txt"}, {"resource": PREFIX+"a.txt"}):
            with self.subTest(change=change):
                sha = self.install(lambda rows: rows[1].update(change))
                with self.assertRaises(ManagerError) as result:
                    self.manager.export_documents(NAME, sha, self.output)
                self.assertEqual(result.exception.diagnostic["cause"]["code"], "documents.invalid")
                self.assertFalse(self.output.exists())
                self.manager.uninstall(NAME)


if __name__ == "__main__":
    unittest.main()
