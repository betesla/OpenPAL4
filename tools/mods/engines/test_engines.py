"""Local-only Windows process tests. All payloads and keys are disposable."""
import json
import platform
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from engines import EngineStore, atomic, digest


PROBE = """
import os, sys
assert '--pal4-engine-health' in sys.argv
env = os.environ
user = sys.argv[sys.argv.index('--save-root') + 1]
assert os.path.isfile(env['PAL4_ENGINE_LOCK'])
with open(os.path.join(user, 'save', '1.dat'), 'ab') as f:
    f.write(b'test branch')
with open(env['PAL4_ENGINE_RECEIPT'], 'wb') as f:
    f.write(env['PAL4_ENGINE_CHALLENGE'].encode())
"""


@unittest.skipUnless(sys.platform == "win32", "Windows PE launch contract")
class NativeTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        self.store = EngineStore(self.base / "manager")
        self.lock = self.base / "profile.lock"
        self.lock.write_text(json.dumps(dict(format=1, hostApi="1.0.0", base="test", packages={"test": {}},
                                             capabilities=["combat"])))
        self.saves = self.base / "source"
        self.saves.mkdir()
        (self.saves / "1.dat").write_bytes(b"original")
        self.signer = Ed25519PrivateKey.generate()
        self.publisher = "test/OpenPAL4"
        self.key = self.signer.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw).hex()

    def fixture(self, v="0.1.2", script=PROBE, extra=None, **kwargs):
        # Exercise the real Windows loader, not a fake subprocess success callback.
        folder = self.base / v
        folder.mkdir(exist_ok=True)
        payload = folder / "OpenPAL4-Windows.zip"
        home = Path(sys.base_prefix)
        dll = f"python{sys.version_info.major}{sys.version_info.minor}"
        with zipfile.ZipFile(payload, "w") as z:
            z.write(home / "python.exe", "engine.exe")
            z.write(home / (dll + ".dll"), dll + ".dll")
            for crt in home.glob("vcruntime*.dll"):
                z.write(crt, crt.name)
            z.writestr(dll + "._pth", str(home / "Lib") + "\n")
            z.writestr("probe.py", script)
            if extra:
                z.writestr(extra, b"bad")
        m = dict(platform="windows", versionName=v, portVersion=v, coreVersion="1.9.0",
                 tag="windows-v" + v, file=payload.name, size=payload.stat().st_size,
                 sha256=digest(payload.read_bytes()), nativeSource=self.publisher,
                 nativeArch=platform.machine().lower(), nativeEntry="engine.exe", nativeBootstrap="probe.py",
                 nativeAbi="1.0.0", nativeCapabilities="combat")
        m.update(kwargs)
        manifest, signature = folder / "windows.json", folder / "signature"
        manifest.write_bytes(json.dumps(m).encode())
        signature.write_bytes(self.signer.sign(manifest.read_bytes()))
        return manifest, signature

    def trust(self):
        self.store.trust(self.publisher, self.key, accept_native=True)

    def test_independent_trust_and_signed_metadata(self):
        paths = self.fixture()
        with self.assertRaisesRegex(ValueError, "consent"):
            self.store.trust(self.publisher, self.key)
        with self.assertRaisesRegex(ValueError, "untrusted"):
            self.store.install(*paths)
        self.trust()
        with self.assertRaisesRegex(ValueError, "keyChanged"):
            self.store.trust(self.publisher, "ff" * 32, accept_native=True)
        paths[0].write_bytes(paths[0].read_bytes().replace(b"engine.exe", b"other.exe"))
        with self.assertRaisesRegex(ValueError, "signature"):
            self.store.install(*paths)
        for patch in (dict(tag="switch-v0.1.2"), dict(portVersion="0.1.3"), dict(coreVersion="1.02.0"),
                      dict(nativeArch="unknown"), dict(sha256="f" * 64), dict(extra="../unsafe"),
                      dict(extra="ENGINE.EXE"), dict(extra="nul.txt"), dict(extra="a.txt:ads")):
            with self.subTest(patch=patch), self.assertRaises(ValueError):
                self.store.install(*self.fixture(**patch))
        self.assertEqual(self.store.status()["installed"], {})

    def test_abi(self):
        self.trust()
        for v, patch in (("0.2.1", dict(nativeAbi="1.1.0")), ("0.2.2", dict(nativeCapabilities="audio"))):
            slot = self.store.install(*self.fixture(v, **patch))
            with self.assertRaisesRegex(ValueError, "lock."):
                self.store.activate(slot, self.lock)
        self.assertIsNone(self.store.status()["active"])
        self.assertFalse(self.store.branches.exists())

    def test_two_versions_private_saves_and_restart(self):
        self.trust()
        a = self.store.install(*self.fixture())
        self.assertIsNone(self.store.status()["active"])
        good = self.store.activate(a, self.lock, self.saves)
        first = self.store.branches / good["branch"] / "user/save/1.dat"
        self.assertEqual(first.read_bytes(), b"originaltest branch")
        for v, script, reason in (("0.1.3", PROBE + "\nraise SystemExit(7)", "health.exit"),
                                  ("0.1.4", "pass", "health.receipt"),
                                  ("0.1.5", "import time; time.sleep(20)", "TimeoutExpired")):
            b = self.store.install(*self.fixture(v, script))
            with self.assertRaises((ValueError, subprocess.TimeoutExpired)):
                self.store.activate(b, self.lock, self.saves, timeout=1 if reason == "TimeoutExpired" else 15)
            self.assertEqual(self.store.status()["failure"]["reason"], reason)
            self.assertEqual(self.store.status()["active"], good)
            self.assertIn(b, self.store.status()["installed"])
        state = self.store.status()
        atomic(self.store.state, dict(healthy=[good], pending=state["failure"]["candidate"]))
        with self.assertRaisesRegex(ValueError, "recovery.required"):
            self.store.activate(a, self.lock)
        recovery = subprocess.run([sys.executable, "-B", "-m", "tools.mods.engines", "--root",
                                   self.store.root, "recover"], cwd=Path(__file__).resolve().parents[3],
                                  capture_output=True, timeout=30)
        self.assertEqual(recovery.returncode, 0, (recovery.stdout, recovery.stderr))
        self.assertEqual(json.loads(recovery.stdout), {"ok": True, "data": good})
        restart = EngineStore(self.store.root)
        self.assertIsNone(restart.status()["pending"])
        c = restart.install(*self.fixture("0.1.6"))
        latest = restart.activate(c, self.lock, self.saves)
        self.assertNotEqual(good["branch"], latest["branch"])
        self.assertEqual(restart.rollback(), good)
        self.assertTrue((restart.branches / latest["branch"]).is_dir())
        restart.activate(c, self.lock)
        (restart.slots / c / "payload.zip").write_bytes(b"tamper")
        self.assertEqual(restart.recover(), good)
        self.assertEqual(first.read_bytes(), b"originaltest branch")
        self.assertEqual((self.saves / "1.dat").read_bytes(), b"original")
