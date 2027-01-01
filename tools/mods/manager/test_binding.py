"""Windows private-engine health / manager atomicity, no game window or build."""
import json
from pathlib import Path
from types import SimpleNamespace
import sys
import unittest
from unittest.mock import patch

from handoff import bind_engine, recover_engine, rollback_engine, verified_game
from manager import ManagerError, atomic, digest, encoded, read
from test_manager import FakeManager
from engines import test_engines


class Plan(FakeManager):
    def _call(self, op, *args):
        if op != "plan":
            return super()._call(op, *args)
        profile = read(Path(args[2]), None)
        packages = [profile["base"], *profile["enabled"]]
        lock = {"format": 1, "hostApi": "1.0.0", "capabilities": [], "base": profile["base"],
                "packages": {key: {} for key in packages}, "order": packages}
        if profile["base"] == "demo.world":
            lock["providers"] = {"world.grid": [profile["base"]]}
        return {"lock": lock, "lockSha256": digest(encoded(lock))}


@unittest.skipUnless(sys.platform == "win32", "Windows signed-slot test")
class BindingTests(unittest.TestCase):
    def setUp(self):
        # Reuse the Windows native trust tests' signed local Python PE as a
        # health-only engine. This is not a claim about chapter rendering.
        native = test_engines.NativeTest()
        native.setUp()
        self.addCleanup(native.doCleanups)
        native.trust()
        self.native = native
        self.store = native.store
        self.manager = Plan(native.base / "config", native.base / "not-used")
        for name in ("demo.base", "demo.extension", "demo.world"):
            self.manager.trust_package(name, name, "1" * 64)
            path = native.base / name
            atomic(path, {"id": name, "version": "1.0.0"})
            self.manager.install_batch([{"id": name, "author": name, "path": path}])
        self.slot = self.store.install(*native.fixture())
        self.clean = self.manager.preview({"base": "demo.base", "enabled": []})
        self.extra = self.manager.preview({"base": "demo.base", "enabled": ["demo.extension"]})
        (native.saves / ".pal4-branches").mkdir()
        (native.saves / ".pal4-branches/1-10-20.dat").write_bytes(b"retained")
        self.first = bind_engine(self.manager, self.store, self.slot, candidate=self.clean, saves=native.saves)

    def save(self, binding):
        return self.store.branches / binding["branch"] / "user/save/1.dat"

    def assert_current(self, binding):
        self.assertEqual(self.manager.status()["binding"], binding)
        self.assertEqual(self.store.status()["active"]["branch"], binding["branch"])
        launch = verified_game(self.manager, self.store, run=lambda *a, **kw: SimpleNamespace(returncode=0))
        self.assertEqual(launch["planned"], binding["planned"])
        self.assertEqual(Path(launch["privateBranch"]).name, binding["branch"])

    def test_campaigns_follow_compatible_rebind(self):
        key = "f" * 64
        def slot(binding):
            return self.save(binding).parent.parent / ".pal4-profiles" / key / "save/2.dat"
        old = slot(self.first)
        old.parent.mkdir(parents=True)
        old.write_bytes(b"campaign")
        second = bind_engine(self.manager, self.store, self.slot, candidate=self.extra)
        self.assertEqual(slot(second).read_bytes(), b"campaign")
        slot(second).write_bytes(b"new")
        self.assertEqual(old.read_bytes(), b"campaign")
        rollback_engine(self.manager, self.store)
        self.assert_current(self.first)
        self.assertEqual(old.read_bytes(), b"campaign")

    def test_full_pair(self):
        m, s = self.manager, self.store
        self.assert_current(self.first)
        with self.assertRaisesRegex(ValueError, "engine.useManagerBinding"):
            s.rollback()
        self.assertEqual(self.save(self.first).read_bytes(), b"originaltest branch")
        self.assertEqual((self.native.saves / "1.dat").read_bytes(), b"original")
        with self.assertRaises(ManagerError):
            m.activate(self.extra)
        broken = s.install(*self.native.fixture("0.1.3", script="pass"))
        with self.assertRaisesRegex(ValueError, "health.receipt"):
            bind_engine(m, s, broken, candidate=self.extra)
        self.assert_current(self.first)
        next_slot = s.install(*self.native.fixture("0.2.1"))
        second = bind_engine(m, s, next_slot, candidate=self.extra)
        self.assert_current(second)
        self.assertEqual(self.save(second).read_bytes(), b"originaltest branchtest branch")
        self.assertEqual(self.save(self.first).read_bytes(), b"originaltest branch")
        other = m.preview({"base": "demo.world", "enabled": []})
        third = bind_engine(m, s, next_slot, candidate=other)
        self.assertEqual(self.save(third).read_bytes(), b"test branch")
        def world_run(argv, **options):
            self.assertIn("--world", argv)
            self.assertNotIn("--data", argv)
            self.assertEqual(argv[argv.index("--world")+1], s.branches / third["branch"] / "mod-root")
            return SimpleNamespace(returncode=0)
        verified_game(m, s, run=world_run, require_data=True)
        verified_game(m, s, run=world_run, data=self.native.base / "absent")
        grid_slot = self.save(third).parent / "world.dat"
        grid_slot.write_bytes(b"isolated")
        resumed = bind_engine(m, s, self.slot, candidate=other)
        self.assertEqual((self.save(resumed).parent / "world.dat").read_bytes(), b"isolated")
        self.assertEqual(self.save(resumed).read_bytes(), b"test branch")
        self.assertEqual(rollback_engine(m, s), third)
        fourth = bind_engine(m, s, self.slot, candidate=self.clean)
        self.assertFalse((self.save(fourth).parent / "world.dat").exists())
        with self.assertRaises(ManagerError):
            verified_game(m, s, run=lambda *args, **kw: self.fail(), require_data=True)
        self.assertEqual(self.save(fourth).read_bytes(), b"originaltest branchtest branchtest branch")
        self.assertEqual((self.save(fourth).parent / ".pal4-branches/1-10-20.dat").read_bytes(), b"retained")
        self.assertEqual(rollback_engine(m, s), third)
        self.assertEqual(rollback_engine(m, s), second)
        self.assertEqual(rollback_engine(m, s), self.first)
        self.assert_current(self.first)
        self.assertTrue(self.save(third).is_file())

    def _upgrade_bound_base(self):
        m=self.manager
        old=m._state()["installed"]["demo.base"].copy()
        path=self.native.base/"updated-base.p4mod"
        atomic(path,{"id":"demo.base","role":"base","version":"1.3.0"})
        m.install_batch([{"id":"demo.base","author":"demo.base","path":path}])
        newer=m._state()["installed"]["demo.base"].copy()
        candidate=m.preview({"base":"demo.base","enabled":[]})
        binding=bind_engine(m,self.store,self.slot,candidate=candidate)
        return old,newer,binding

    def test_bound_base_rollback_updates_index_and_binding(self):
        old,newer,binding=self._upgrade_bound_base()
        self.assert_current(binding)
        self.assertEqual(rollback_engine(self.manager,self.store),self.first)
        self.assertEqual(self.manager._state()["installed"]["demo.base"],old)
        self.assert_current(self.first)
        self.assertEqual(self.manager.preview({"base":"demo.base","enabled":[]})["installed"]["demo.base"],old)

    def test_bound_base_stale_index_fails_closed(self):
        old,newer,binding=self._upgrade_bound_base()
        state=self.manager._state()
        state["installed"]["demo.base"]["source"]="changed outside bound generation"
        atomic(self.manager.root/"state.json",state)
        with self.assertRaises(ManagerError): rollback_engine(self.manager,self.store)
        self.assertEqual(self.store.status()["active"]["branch"],binding["branch"])
        self.assertEqual(self.manager._state()["active"],binding["planned"])

    def test_bound_base_rollback_failure_and_recovery(self):
        old,newer,binding=self._upgrade_bound_base()
        with patch("handoff.atomic",side_effect=OSError("simulated manager commit failure")):
            with self.assertRaises(OSError): rollback_engine(self.manager,self.store)
        self.assert_current(binding)
        self.assertEqual(self.manager._state()["installed"]["demo.base"],newer)
        # Simulate abrupt termination after engine pointer publication but before
        # the single manager marker: recovery must select the committed pair.
        before=self.store._state()
        state=dict(before,healthy=before["healthy"][1:]+before["healthy"][:1])
        from handoff import engine_atomic
        engine_atomic(self.store.state,state)
        with self.assertRaises(ManagerError):
            verified_game(self.manager,self.store,run=lambda *a,**kw:self.fail("mixed pair launched"))
        self.assertEqual(recover_engine(self.manager,self.store),binding)
        self.assertEqual(self.manager._state()["installed"]["demo.base"],newer)
        self.assert_current(binding)

    def test_interrupted_and_corrupt(self):
        m, s = self.manager, self.store
        with patch("handoff.atomic", side_effect=OSError("simulated failure")):
            with self.assertRaises(OSError):
                bind_engine(m, s, self.slot, candidate=self.extra)
        self.assert_current(self.first)
        prior = m._state()
        bind_engine(m, s, self.slot, candidate=self.extra)
        atomic(m.root / "state.json", prior)  # simulated loss before final pointer
        with self.assertRaises(ManagerError):
            verified_game(m, s, run=lambda *a, **kw: self.fail("uncommitted pair launched"))
        self.assertEqual(recover_engine(m, s), self.first)
        second = bind_engine(m, s, self.slot, candidate=self.extra)
        (s.branches / second["branch"] / "mod-root/library/demo.extension.p4mod").write_bytes(b"corrupt")
        self.assertEqual(recover_engine(m, s), self.first)
        self.assert_current(self.first)


if __name__ == "__main__":
    unittest.main()
