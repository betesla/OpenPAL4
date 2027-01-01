"""No child process, GUI, network or native host is started by these tests."""
from contextlib import contextmanager
import json
from pathlib import Path
from types import SimpleNamespace
import tempfile
import unittest
from unittest.mock import patch

from handoff import local_entry_config, verified_game
from manager import ManagerError


class ManagerStub:
    def __init__(self, root):
        self.root = root
        self.generation = root / "generations" / "candidate-one"
        self.generation.mkdir(parents=True)
        (self.generation / "lock.json").write_text('{"base":"pal4.base"}', encoding="utf-8")
        (self.generation / "installed.json").write_text('{}', encoding="utf-8")
        self.active = "candidate-one"
    def _state(self): return {"active": self.active}
    def _verify_generation(self, root, installed): pass
    def _call(self, *args): return {"lock": {"base": "pal4.base"}}


class EngineStub:
    def __init__(self):
        self.entry = {"slot":"one", "modRootSha256":"same"}
        self.lock = {"base":"pal4.base"}
        self.pending = None
    @contextmanager
    def _exclusive(self): yield
    def _state(self): return {"pending": self.pending, "healthy":[self.entry]}
    def _branch(self, entry): return Path("branch"), self.lock
    @contextmanager
    def _launch(self, entry): yield ["fixed-executable"], {"cwd":"private"}


class HandoffTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(); self.addCleanup(self.temp.cleanup)
        self.manager = ManagerStub(Path(self.temp.name)); self.store = EngineStub()
        self.run = unittest.mock.Mock(return_value=SimpleNamespace(returncode=0))
    @patch("handoff.mod_root_hash", return_value="same")
    def test_matching_launch_and_no_shell(self, unused):
        result = verified_game(self.manager, self.store, self.run)
        self.assertEqual(result["returncode"], 0)
        self.run.assert_called_once_with(["fixed-executable", "--play"], check=True, cwd="private")
        self.assertIsNone(result["runtimeLoaded"])
    @patch("handoff.mod_root_hash", return_value="different")
    def test_mismatch_and_pending_never_launch(self, unused):
        with self.assertRaises(ManagerError): verified_game(self.manager, self.store, self.run)
        self.store.pending = {"slot":"interrupted"}
        with self.assertRaises(ManagerError): verified_game(self.manager, self.store, self.run)
        self.run.assert_not_called()
    @patch("handoff.mod_root_hash", return_value="same")
    def test_different_lock_never_launches(self, unused):
        self.store.lock = {"base":"other"}
        with self.assertRaises(ManagerError): verified_game(self.manager, self.store, self.run)
        self.run.assert_not_called()
    def test_entry_rejects_relative_or_extra_arguments(self):
        config = Path(self.temp.name) / "manager-launch.json"
        config.write_text(json.dumps({"host":"relative", "managerRoot":str(Path(self.temp.name)), "engineRoot":str(Path(self.temp.name))}))
        with self.assertRaises(ValueError): local_entry_config(config)
        config.write_text(json.dumps({"host":str(config), "managerRoot":str(config), "engineRoot":str(config), "arguments":"--bad"}))
        with self.assertRaises(ValueError): local_entry_config(config)


if __name__ == "__main__": unittest.main()
