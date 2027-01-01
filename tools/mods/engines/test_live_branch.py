"""No process or real packages. Exercise only the private branch handoff."""
import json
from contextlib import nullcontext
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import engines


class LiveBranchTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.store = engines.EngineStore(temp.name)
        self.meta = {"nativeAbi": "1.0.0", "nativeCapabilities": ""}
        self.source = self.store.root / "export"
        self.source.mkdir()
        (self.source / "profile.lock").write_bytes(b'{"unrelated":true}')

    def fixture(self, token="a", with_root=True):
        branch = self.store.branches / (token * 32)
        (branch / "user/save").mkdir(parents=True)
        (branch / "logs").mkdir()
        raw = json.dumps({"format": 1, "base": "sample", "packages": {"sample": {}},
                          "hostApi": "1.0.0", "settings": {"sample": {"id": token}}},
                         indent=2).encode("utf8") + b"\n"
        (branch / "profile.lock").write_bytes(raw)
        entry = {"branch": branch.name, "slot": "2" * 64, "lock": engines.digest(raw)}
        if with_root:
            root = branch / "mod-root"
            (root / "library").mkdir(parents=True)
            (root / "library/sample.p4mod").write_bytes(b"metadata fixture only")
            for name in ("profile.json", "trust.json"):
                (root / name).write_bytes(b"{}")
            entry["modRootSha256"] = engines.mod_root_hash(root)
        return branch, entry, raw

    def launch_gate(self, entry):
        with patch.object(self.store, "_metadata", return_value=self.meta), \
             patch.object(engines, "unpack", return_value=Path("not-executed")), \
             patch.object(engines.subprocess, "run", side_effect=AssertionError("must not start")):
            with self.store._launch(entry) as (_, options):
                return Path(options["env"]["PAL4_ENGINE_LOCK"])

    def test_private_migration_and_reopen(self):
        branch, entry, raw = self.fixture()
        target = branch / "mod-root/lock.json"
        proposal = target.with_name("live-settings.json")
        prior = b'{"revision":"unchanged"}'
        proposal.write_bytes(prior)
        self.store._branch(entry)
        self.assertFalse(target.exists())  # inspecting a branch is read-only
        self.assertEqual(self.launch_gate(entry), branch / "profile.lock")
        self.assertEqual(target.read_bytes(), raw)
        self.assertFalse(target.samefile(branch / "profile.lock"))
        stat = target.stat()
        self.launch_gate(entry)
        self.assertEqual(target.stat().st_mtime_ns, stat.st_mtime_ns)
        self.assertEqual(target.stat().st_ino, stat.st_ino)
        self.assertEqual(proposal.read_bytes(), prior)
        self.assertEqual((branch / "profile.lock").read_bytes(), raw)
        self.assertEqual(engines.mod_root_hash(target.parent), entry["modRootSha256"])
        self.assertEqual(list(self.source.iterdir()), [self.source / "profile.lock"])

    def test_corruption_is_not_silently_repaired(self):
        branch, entry, raw = self.fixture()
        target = branch / "mod-root/lock.json"
        target.write_bytes(b"stale")
        with self.assertRaisesRegex(ValueError, "branch.liveLock"):
            self.launch_gate(entry)
        self.assertEqual(target.read_bytes(), b"stale")
        self.assertEqual((branch / "profile.lock").read_bytes(), raw)
        target.unlink()
        (branch / "profile.lock").write_bytes(b"other")
        with self.assertRaisesRegex(ValueError, "branch.lock"):
            self.launch_gate(entry)
        self.assertFalse(target.exists())

    def test_rollback_never_promotes_the_wrong_settings(self):
        a, old, first = self.fixture("a")
        b, new, second = self.fixture("b")
        (a / "mod-root/live-settings.json").write_bytes(b"old")
        (b / "mod-root/live-settings.json").write_bytes(b"new")
        self.launch_gate(new)
        engines.atomic(self.store.state, {"healthy": [new, old], "pending": None})
        with patch.object(self.store, "_metadata", return_value=self.meta), \
             patch.object(engines, "unpack", return_value=Path("not-executed")), \
             patch.object(self.store, "_exclusive", return_value=nullcontext()):
            self.assertEqual(self.store.rollback(), old)
        for branch, lock, edits in [(a, first, b"old"), (b, second, b"new")]:
            self.assertEqual((branch / "mod-root/lock.json").read_bytes(), lock)
            self.assertEqual((branch / "mod-root/live-settings.json").read_bytes(), edits)

    def test_publication_error_preserves_original(self):
        branch, entry, raw = self.fixture()
        with patch.object(engines.os, "fsync", side_effect=OSError("disk")):
            with self.assertRaises(OSError):
                self.launch_gate(entry)
        self.assertFalse((branch / "mod-root/lock.json").exists())
        self.assertFalse(list((branch / "mod-root").glob(".generation-*")))
        self.assertEqual((branch / "profile.lock").read_bytes(), raw)

    def test_no_writable_root_created_for_bare_slot(self):
        branch, entry, _ = self.fixture(with_root=False)
        self.launch_gate(entry)
        self.assertFalse((branch / "mod-root").exists())


if __name__ == "__main__":
    unittest.main()
