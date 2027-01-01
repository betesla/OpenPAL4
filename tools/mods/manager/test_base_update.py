"""Base revision guard with the existing fake host; no game required."""
import json
import unittest
from test_manager import ManagerTests
from manager import ManagerError, release_version

class BaseUpdateTests(ManagerTests):
    def test_release_ordering(self):
        self.assertGreater(release_version("1.3.0"), release_version("1.1.0"))
        for invalid in ("1.3", "1.03.0", "1.3.0-rc1", "-1.0.0"):
            with self.assertRaises(ManagerError): release_version(invalid)

    def test_guard_and_old_generation(self):
        def write(version, extra=""):
            self.package.write_text(json.dumps({"id":"alice.sword", "version":version, "role":"base", "extra":extra}), encoding="utf8")
        write("1.1.0"); self.m.install_batch([self.entry])
        original=self.m.status()["installed"]["alice.sword"]
        candidate=self.m.preview({"base":"alice.sword","enabled":[]}); self.m.activate(candidate)
        for version,extra in (("1.1.0","different"),("1.0.0",""),("1.3.0-rc1","")):
            write(version,extra)
            with self.assertRaises(ManagerError): self.m.install_batch([self.entry])
            self.assertEqual(self.m.status()["installed"]["alice.sword"],original)
        write("1.3.0"); self.m.install_batch([self.entry])
        self.assertEqual(self.m.status()["installed"]["alice.sword"]["version"],"1.3.0")
        self.assertEqual(self.m.status()["planned"],candidate["root"].split("/")[-1].split("\\")[-1])
        new=self.m.preview({"base":"alice.sword","enabled":[]}); self.m.activate(new)
        self.m.rollback_base()
        self.assertEqual(self.m.status()["installed"]["alice.sword"],original)
        self.assertEqual(self.m.status()["planned"],__import__("pathlib").Path(candidate["root"]).name)
