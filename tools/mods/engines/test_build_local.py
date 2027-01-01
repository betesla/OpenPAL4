"""Mock compiler commands in a disposable repository; never build a real project."""
import hashlib
import json
import platform
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from engines.build_local import build
from engines import EngineStore
from engines.android_store import AndroidStore


def git(root,*args):return subprocess.run(["git","-C",str(root),*args],check=True,capture_output=True).stdout

class PipelineTests(unittest.TestCase):
    def setUp(self):
        self.t=tempfile.TemporaryDirectory();self.addCleanup(self.t.cleanup);self.root=Path(self.t.name)
        self.repo=self.root/"repo";self.repo.mkdir();git(self.repo,"init","-q")
        git(self.repo,"config","user.email","test@example.invalid");git(self.repo,"config","user.name","Test")
        (self.repo/"source.txt").write_text("old\n");git(self.repo,"add","source.txt");git(self.repo,"commit","-qm","base")
        self.commit=git(self.repo,"rev-parse","HEAD").decode().strip();(self.repo/"source.txt").write_text("new\n")
        self.patch=self.root/"fix.patch";self.patch.write_bytes(git(self.repo,"diff","--binary"));git(self.repo,"checkout","--","source.txt")
        self.key=Ed25519PrivateKey.generate();self.pem=self.root/"key.pem"
        self.pem.write_bytes(self.key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
    def run_build(self,target,script,artifact,**extra):
        plan=self.root/(target+".json");plan.write_text(json.dumps({"commands":[[sys.executable,"-c",script,"{build}"]],"artifact":artifact}))
        return build(repo=self.repo,commit=self.commit,patch=self.patch,patch_sha256=hashlib.sha256(self.patch.read_bytes()).hexdigest(),
            plan_path=plan,key_path=self.pem,output=self.root/(target+"-output"),target=target,publisher="test/engine",release="1.2.3",
            abi="1.0.0",arch=platform.machine().lower(),entry="engine.exe",**extra)
    @unittest.skipUnless(sys.platform=="win32", "Windows PE fixture")
    def test_windows_real_manager_install(self):
        script="import pathlib,shutil,sys;p=pathlib.Path(sys.argv[1])/'out';p.mkdir();shutil.copyfile(sys.executable,p/'engine.exe')"
        result=self.run_build("windows",script,"out");store=EngineStore(self.root/"manager")
        store.trust("test/engine",result["publicKey"],accept_native=True);slot=store.install(result["manifest"],result["signature"])
        self.assertIn(slot,store.status()["installed"]);self.assertIsNone(store.status()["active"])
        self.assertEqual((self.repo/"source.txt").read_text(),"old\n")
    def test_excess_parallel_rejected_without_launch(self):
        from engines.build_local import _run_commands
        with self.assertRaisesRegex(ValueError,"parallel"):
            _run_commands({"commands":[["ninja","-j99"]]},self.repo,self.root)
    def test_android_wrong_certificate_rejected(self):
        script="import pathlib,sys;(pathlib.Path(sys.argv[1])/'app.apk').write_bytes(b'fake fixture')"
        info={"applicationId":"org.pal4.port.vkmods","versionCode":12,"apkSignerSha256":"b"*64}
        with self.assertRaisesRegex(ValueError,"android.identity"):
            self.run_build("android",script,"app.apk",android_cert="a"*64,apksigner="fixture",apkanalyzer="fixture",inspector=lambda *a:info)
    def test_android_candidate_only_not_installed(self):
        script="import pathlib,sys;(pathlib.Path(sys.argv[1])/'app.apk').write_bytes(b'fake fixture')"
        info={"applicationId":"org.pal4.port.vkmods","versionCode":12,"apkSignerSha256":"a"*64}
        result=self.run_build("android",script,"app.apk",android_cert="a"*64,apksigner="fixture",apkanalyzer="fixture",inspector=lambda *a:info)
        store=AndroidStore(self.root/"android-store");store.trust("test/engine",result["publicKey"],accept_native=True)
        record=store.install(result["manifest"],result["signature"]);self.assertFalse(record["installed"])
        self.assertTrue(record["systemConfirmationRequired"])

if __name__=="__main__":unittest.main()
