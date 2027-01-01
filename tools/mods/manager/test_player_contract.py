"""No executable, key generation, signature, network, Tk window or game needed."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]
from engines import compatible, mod_root_hash
from engines.package import native_capabilities
from handoff import local_entry_config, ui_arguments
from manager import ManagerError
from launch_trial import trial_command


class NativeCapabilities(unittest.TestCase):
    def test_versioned_and_legacy(self):
        self.assertEqual(native_capabilities(""), set())
        self.assertEqual(native_capabilities("legacy:x-y,vk.input.pointer-drive@1,vk.input.pointer-drive@2"),
                         {"legacy:x-y","vk.input.pointer-drive@1","vk.input.pointer-drive@2"})
        metadata = dict(nativeAbi="1.0.0", nativeCapabilities="legacy:x-y,vk.input.pointer-drive@1")
        lock = dict(format=1, hostApi="1.0.0", base="base", packages={"base":{}},
                    capabilities=["vk.input.pointer-drive@1"])
        compatible(metadata, lock)
        for bad in ("vk.input.pointer-drive@2", "vk.input.pointer-drive", "vk.input"):
            with self.assertRaisesRegex(ValueError, "lock.capability"):
                compatible(metadata, dict(lock,capabilities=[bad]))

    def test_reject_malformed(self):
        for bad in (None, 1, [], "a@0", "@1", "a@", "a@01", "a@-1", "a@+1", "a@@1", "a@1@2",
                    "a.b@1.0", "x..y@1", "a@1,", ",a", "a,,b", "a@1,a@1", "a@1\n", "a@1, b",
                    "a@１", "a@1/", "a@1\\", "a@1*", "a@1\0b"):
            with self.subTest(value=bad),self.assertRaisesRegex(ValueError, "native.capabilities"):
                native_capabilities(bad)


class LocalPaths(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name).resolve()

    def test_private_ui_only(self):
        path=self.root/"manager-launch.json"
        params=dict(host=str(self.root/"host.exe"),managerRoot=str(self.root/"mgr"),engineRoot=str(self.root/"engines"))
        path.write_text(json.dumps(params),"utf8")
        self.assertEqual(local_entry_config(path),params)
        self.assertEqual(ui_arguments(None),[])
        for extra in ({"ui":"relative"}, {"ui":3}, {"rmlui":"other"}):
            path.write_text(json.dumps(dict(params,**extra)),"utf8")
            with self.assertRaises(ValueError):
                local_entry_config(path)
        ui=self.root/"portable"
        path.write_text(json.dumps(dict(params,ui=str(ui))),"utf8")
        with self.assertRaises(ManagerError):
            ui_arguments(local_entry_config(path)["ui"])
        (ui/"layouts").mkdir(parents=True)
        (ui/"layouts/MainWindow.rml").write_bytes(b"test fixture")
        self.assertEqual(ui_arguments(local_entry_config(path)["ui"]),["--rmlui-data",str(ui)])

    def test_trial_matches_native_gate(self):
        branch=self.root/"normal"
        source=branch/"mod-root"
        (source/"library").mkdir(parents=True)
        (source/"library/example.p4mod").write_bytes(b"not a real package, tests path construction only")
        for key in ("trust","profile","live-settings"):
            (source/(key+".json")).write_bytes(b"{}")
        (branch/"profile.lock").write_bytes(b'{"base":"example"}')
        lock=hashlib.sha256((branch/"profile.lock").read_bytes()).hexdigest()
        original=mod_root_hash(source)
        args=["engine.exe","--save-root",branch/"user","--logs",branch/"logs","--play","--data",self.root]
        options=dict(cwd=branch,env=dict(PAL4_ENGINE_LOCK=str(branch/"profile.lock"),
                    PAL4_ENGINE_LOCK_SHA256=lock,PAL4_MOD_STORE=str(self.root/"store")))
        trial=self.root/"trial"
        (trial/"user/save").mkdir(parents=True)
        (trial/"user/save/0.dat").write_bytes(b"isolated synthetic bytes")
        with self.assertRaises(ManagerError):
            trial_command(args+["--save-root",branch/"user"],options,trial,original)
        with self.assertRaises(ManagerError):
            trial_command(args,options,trial,"0"*64)
        command,out=trial_command(args,options,trial,original)
        self.assertEqual(out["cwd"],trial)
        self.assertEqual(command[command.index("--save-root")+1],trial/"user")
        self.assertEqual(command[command.index("--logs")+1],trial/"logs")
        self.assertEqual(command[-2:],["--load-slot","0"])
        self.assertEqual(mod_root_hash(trial/"mod-root"),original)
        self.assertFalse((trial/"mod-root/live-settings.json").exists())
        self.assertEqual(out["env"]["PAL4_ENGINE_LOCK"],str(trial/"profile.lock"))
        self.assertEqual(out["env"]["PAL4_MOD_STORE"],options["env"]["PAL4_MOD_STORE"])
        self.assertEqual((trial/"mod-root/lock.json").read_bytes(),(branch/"profile.lock").read_bytes())
        self.assertEqual(options["env"]["PAL4_ENGINE_LOCK"],str(branch/"profile.lock"))
        self.assertEqual((trial/"mod-root/library/example.p4mod").stat().st_nlink,1)
        self.assertFalse((branch/"user").exists())


if __name__ == "__main__":
    with patch("subprocess.run",side_effect=AssertionError("unexpected process")):
        unittest.main()
