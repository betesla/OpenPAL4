"""Unit contracts with a fake host; real host integration is opt-in."""
import importlib.util
import json
import os
import subprocess
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from manager import Manager, ManagerError, digest


class StreamToolTests(unittest.TestCase):
    def test_split_dedup_and_repeat(self):
        spec = importlib.util.spec_from_file_location("streams", Path(__file__).parents[1] / "streams.py")
        streams = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(streams)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            asset, descriptor, store = root / "a", root / "content" / "a.json", root / "store"
            chunk = b"a" * 65536
            asset.write_bytes(chunk * 2 + b"end")
            report = streams.split(asset, descriptor, store, 65536)
            self.assertEqual(report["writtenBytes"], len(chunk) + 3)
            self.assertEqual(json.loads(descriptor.read_bytes()), {"schema": 1, "size": 131075,
                             "chunkSize": 65536, "chunks": [digest(chunk)]*2 + [digest(b"end")]})
            self.assertEqual(streams.split(asset, descriptor, store, 65536)["writtenBytes"], 0)
            (store / digest(b"end")).write_bytes(b"BAD")
            with self.assertRaises(ValueError): streams.split(asset, descriptor, store, 65536)
            with self.assertRaises(ValueError): streams.split(asset, descriptor, store, 65537)
            with self.assertRaises(ValueError): streams.split(asset, asset, store)
            asset.write_bytes(b"")
            streams.split(asset, descriptor, store)
            self.assertEqual(json.loads(descriptor.read_bytes())["chunks"], [])


class FakeManager(Manager):
    def _call(self, command, *args):
        if command == "inspect":
            return json.loads(Path(args[0]).read_text(encoding="utf-8"))
        if command == "stream-plan":
            return json.loads(Path(args[0]).read_text(encoding="utf-8"))["blocks"]
        profile = json.loads(Path(args[2]).read_text(encoding="utf-8"))
        if profile.get("conflict"): raise ManagerError("host.rejected", "conflict")
        lock = {"order": profile.get("enabled", []), "providers": profile.get("providers", {})}
        blocks = {}
        for name in lock["order"]:
            path = Path(args[0]) / (name + ".p4mod")
            if path.exists(): blocks.update(json.loads(path.read_text(encoding="utf-8")).get("blocks", {}))
        return {"lock": lock, "lockSha256": digest(json.dumps(lock, sort_keys=True).encode()),
                "functions": {}, "streams": blocks}


class ManagerTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.path = Path(self.tmp.name); self.m = FakeManager(self.path / "manager", self.path / "host")
        self.m.trust_author("alice", "alice.", "1" * 64)
        self.package = self.path / "source.p4mod"
        self.package.write_text(json.dumps({"id": "alice.sword", "version": "1.0.0"}), encoding="utf-8")
        self.entry = {"id": "alice.sword", "author": "alice", "path": self.package}

    def test_exact_signers_and_inactive_storage(self):
        self.m.trust_package("one", "demo.a", "1" * 64)
        self.m.trust_package("two", "demo.b", "2" * 64)
        with self.assertRaises(ManagerError):
            self.m.trust_package("one", "demo.b", "1" * 64)
        with self.assertRaises(ManagerError):
            self.m.trust_package("another", "alice.sword", "2" * 64)
        with self.assertRaises(ManagerError):
            self.m.trust_author("three", "demo.", "3" * 64)
        with self.assertRaises(ManagerError):
            self.m.trust_author("two", "other.", "3" * 64, replace=True)
        with self.assertRaises(ManagerError):
            self.m.cache_catalog("one", "source", {"entries": [{"id": "demo.a.shadow"}]})
        self.m.install_batch([self.entry])
        path = self.m.root / "store" / (digest(self.package.read_bytes()) + ".p4mod")
        path.write_bytes(b"corrupt")
        empty = self.m.preview({"enabled": []})
        self.assertEqual(list((Path(empty["root"]) / "library").iterdir()), [])
        self.m.activate(empty)
        with self.assertRaises(ManagerError):
            self.m.preview({"enabled": ["alice.sword"]})

    def test_cache_unlisting_and_explicit_key_rotation(self):
        self.m.cache_catalog("alice", "offline-source", {"entries": [{"id": "alice.sword"}]})
        self.m.install_batch([self.entry])
        self.m.cache_catalog("alice", "offline-source", {"entries": []})
        self.assertIn("alice.sword", self.m.status()["installed"])
        with self.assertRaises(ManagerError): self.m.trust_author("alice", "alice.", "2" * 64)
        self.assertEqual(self.m.catalog("alice")["document"]["entries"], [])

    def block_fixture(self, name=None):
        payload = b"sample external block"
        source = self.path / "store" / digest(payload)
        source.parent.mkdir(exist_ok=True)
        source.write_bytes(payload)
        doc = {"id": "alice.sword", "version": "1.0.0", "resources": {"stream/x":"content/x.json"},
               "blocks": {name or source.name: len(payload)}}
        self.package.write_text(json.dumps(doc), encoding="utf-8")
        return source, self.m.root / "generations" / "store" / source.name

    def test_block_import_reuse_and_generation_validation(self):
        source, local = self.block_fixture()
        profile = {"enabled":["alice.sword"]}
        external = self.path / "external"
        source.parent.rename(external)
        self.m.install_batch([{**self.entry, "store": external}], validate_profile=profile)
        self.assertEqual(local.read_bytes(), (external / source.name).read_bytes())
        (external / source.name).unlink()
        self.m.install_batch([self.entry])  # already imported, no source needed
        active = self.m.preview(profile)
        previous = local.read_bytes()
        local.write_bytes(b"?" * len(previous))
        # Force a fresh manager to exercise cold verification even on coarse file systems.
        self.m = FakeManager(self.m.root, self.path / "host")
        with self.assertRaises(ManagerError): self.m.activate(active)
        with self.assertRaises(ManagerError): self.m.preview(profile)
        self.assertIsNone(self.m.status()["planned"])
        local.write_bytes(previous)
        self.m.activate(active)
        disabled = self.m.preview({"enabled":[]})
        self.m.activate(disabled)
        local.unlink()
        with self.assertRaises(ManagerError): self.m.rollback()
        self.assertEqual(self.m.status()["planned"], Path(disabled["root"]).name)
        self.m.preview({"enabled":[]})  # missing inactive blocks are irrelevant

    def test_block_source_rejection_and_cancellation(self):
        source, local = self.block_fixture()
        data = source.read_bytes()
        for invalid in (None, b"short", b"?" * len(data)):
            if invalid is None: source.unlink()
            else: source.write_bytes(invalid)
            with self.assertRaises(ManagerError): self.m.install_batch([self.entry])
            self.assertFalse(local.exists())
            self.assertFalse(self.m.status()["installed"])
        source.write_bytes(data)
        os.link(source, self.path / "alias")
        with self.assertRaises(ManagerError): self.m.install_batch([self.entry])
        (self.path / "alias").unlink()
        cancel = iter([False, False, True])
        with self.assertRaises(ManagerError): self.m.install_batch([self.entry], cancelled=lambda: next(cancel))
        self.assertFalse(local.exists())
        self.assertFalse(self.m.status()["installed"])
        self.block_fixture("../unsafe")
        with self.assertRaises(ManagerError): self.m.install_batch([self.entry])

    def test_batch_cancel_conflict_and_rollback(self):
        with self.assertRaises(ManagerError): self.m.install_batch([self.entry], cancelled=lambda: True)
        self.assertEqual(self.m.status()["installed"], {})
        self.m.install_batch([self.entry])
        a = self.m.preview({"base": "pal4.base", "enabled": ["alice.sword"]})
        self.m.activate(a)
        with self.assertRaises(ManagerError): self.m.preview({"conflict": True})
        self.assertEqual(self.m.status()["planned"], Path(a["root"]).name)
        b = self.m.preview({"base": "pal4.base", "enabled": []})
        self.m.activate(b)
        self.assertEqual(self.m.rollback()["planned"], Path(a["root"]).name)
        self.assertIsNone(self.m.status()["runtimeLoaded"])

    def test_stale_and_tampered_candidate(self):
        self.m.install_batch([self.entry])
        candidate = self.m.preview({"enabled": ["alice.sword"]})
        (Path(candidate["root"]) / "lock.json").write_text("{}", encoding="utf-8")
        with self.assertRaises(ManagerError): self.m.activate(candidate)
        self.assertIsNone(self.m.status()["planned"])

    def test_dependency_uninstall_and_cross_author_approval(self):
        self.m.trust_author("bob", "bob.", "2" * 64)
        bob = self.path / "bob.p4mod"
        bob.write_text(json.dumps({"id": "bob.child", "version": "1.0.0",
                                   "requires": {"packages": {"alice.sword": "^1.0.0"}}}), encoding="utf-8")
        entries = [self.entry, {"id": "bob.child", "author": "bob", "path": bob}]
        with self.assertRaises(ManagerError): self.m.install_batch(entries)
        self.m.install_batch(entries, approved_authors=["alice", "bob"])
        with self.assertRaises(ManagerError): self.m.uninstall("alice.sword")
        self.m.uninstall("bob.child")
        self.assertTrue(self.m.uninstall("alice.sword")["retainedContent"])

    def test_signed_feed_verification_and_version_mismatch(self):
        feed = {"id": "alice.sword", "version": "9.0.0", "sha256": "a" * 64,
                "size": 50, "url": "https://example.test/pkg"}
        class Success: returncode = 0
        class Failure: returncode = 1
        with patch("manager.subprocess.run", return_value=Success()):
            self.assertEqual(self.m.signed_feed("alice", json.dumps(feed).encode(), b"s" * 64), feed)
        with patch("manager.subprocess.run", return_value=Failure()):
            with self.assertRaises(ManagerError): self.m.signed_feed("alice", json.dumps(feed).encode(), b"s" * 64)
        with self.assertRaises(ManagerError): self.m.install_batch([{**self.entry, "version": "9.0.0"}])
        self.assertEqual(self.m.status()["installed"], {})

    def test_persistent_task_pause_and_resume(self):
        def paused(url, expected_sha256, size, *, progress, cancelled):
            progress(4, size)
            raise ManagerError("download.cancelled", "paused")
        with patch.object(self.m, "download", side_effect=paused):
            with self.assertRaises(ManagerError): self.m.download_task("job-1", "https://example.test/pkg", "a" * 64, 10)
        reopened = FakeManager(self.path / "manager", self.path / "host")
        self.assertEqual(reopened.task("job-1")["state"], "paused")
        with self.assertRaises(ManagerError): reopened.download_task("job-1", "https://example.test/other", "a" * 64, 10)
        task = reopened.task("job-1"); task["state"] = "downloading"
        (reopened.root / "tasks" / "job-1.json").write_text(json.dumps(task), encoding="utf-8")
        self.assertEqual(reopened.recover()["interrupted"], ["job-1"])
        self.assertEqual(reopened.task("job-1")["state"], "interrupted")

    def test_signed_batch_discrepancy_and_atomic_plan_failure(self):
        payload = self.package.read_bytes()
        feed = {"id": "alice.sword", "version": "1.0.0", "sha256": digest(payload),
                "size": len(payload), "url": "https://example.test/pkg"}
        request = {"author": "alice", "feed": b"feed", "signature": b"x" * 64,
                   "catalog": {"version": "0.9.0", "size": len(payload)}}
        with patch.object(self.m, "signed_feed", return_value=feed), patch.object(self.m, "download_task", return_value=self.package):
            with self.assertRaises(ManagerError): self.m.install_signed_batch([request], {"conflict": True})
            self.assertEqual(self.m.status()["installed"], {})
            outcome = self.m.install_signed_batch([request], {"enabled": ["alice.sword"]})
        self.assertFalse(outcome["activated"])
        self.assertEqual(outcome["mismatches"]["alice.sword"]["version"]["catalog"], "0.9.0")
        self.assertIsNone(self.m.status()["planned"])

    def test_dependency_provider_batch(self):
        self.m.trust_author("bob", "bob.", "2" * 64)
        child = self.path / "child.p4mod"
        child.write_text(json.dumps({"id":"bob.child", "version":"1.0.0", "requires":{"packages":{"alice.sword":"^1.0.0"}}}), encoding="utf-8")
        def feed(package, path):
            data = path.read_bytes()
            return {"id": package, "version": "1.0.0", "sha256": digest(data), "size": len(data), "url": "https://example.test/" + package}
        feeds = {"bob":feed("bob.child", child), "alice":feed("alice.sword", self.package)}
        def download(task_id, url, *args, **kwargs): return child if url.endswith("bob.child") else self.package
        with patch.object(self.m, "signed_feed", side_effect=lambda author, *_: feeds[author]), patch.object(self.m, "download_task", side_effect=download):
            request = {"author":"bob", "feed":b"x", "signature":b"x"*64}
            provider = lambda dep: {"author":"alice", "feed":b"y", "signature":b"y"*64}
            with self.assertRaises(ManagerError):
                self.m.install_signed_batch([request], {"enabled":["bob.child", "alice.sword"]}, dependency_provider=provider)
            self.assertEqual(self.m.status()["installed"], {})
            result = self.m.install_signed_batch([request], {"enabled":["bob.child", "alice.sword"]},
                                                 dependency_provider=provider, approved_authors=["alice","bob"])
        self.assertEqual(set(result["installed"]), {"alice.sword", "bob.child"})


class RealHostTests(unittest.TestCase):
    @unittest.skipUnless(os.environ.get("PAL4_MANAGER_LOCAL_SIGNATURE"), "set PAL4_MANAGER_LOCAL_SIGNATURE for local Node signature test")
    def test_local_signed_feed(self):
        feed = {"id": "alice.sword", "version": "1.0.0", "sha256": "a" * 64,
                "size": 32, "url": "https://example.test/pkg"}
        raw = json.dumps(feed).encode()
        script = "const c=require('crypto'),f=require('fs');const k=c.generateKeyPairSync('ed25519');const x=k.publicKey.export({format:'jwk'}).x;console.log(JSON.stringify({key:Buffer.from(x,'base64url').toString('hex'),sig:c.sign(null,f.readFileSync(0),k.privateKey).toString('hex')}))"
        generated = json.loads(subprocess.run(["node", "-e", script], input=raw, capture_output=True, check=True).stdout)
        with tempfile.TemporaryDirectory() as temp:
            manager = Manager(temp, "unused")
            manager.trust_author("alice", "alice.", generated["key"])
            signature = bytes.fromhex(generated["sig"])
            self.assertEqual(manager.signed_feed("alice", raw, signature), feed)
            with self.assertRaises(ManagerError): manager.signed_feed("alice", raw + b" ", signature)

    @unittest.skipUnless(os.environ.get("PAL4_MANAGER_FIXTURE") and os.environ.get("PAL4_MOD_HOST"),
                         "set PAL4_MANAGER_FIXTURE and PAL4_MOD_HOST for native integration")
    def test_signed_s2_packages(self):
        fixture = Path(os.environ["PAL4_MANAGER_FIXTURE"])
        trust = json.loads((fixture / "trust.json").read_text(encoding="utf-8"))
        profile = json.loads((fixture / "profile.json").read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as temp:
            manager = Manager(temp, os.environ["PAL4_MOD_HOST"])
            entries = []
            for package, key in trust.items():
                author = package.split(".")[0]
                manager.trust_author(author, author + ".", key)
                entries.append({"id": package, "author": author, "path": fixture / "library" / (package + ".p4mod"),
                                "store": fixture / "store"})
            manager.install_batch(entries, approved_authors=list({e["author"] for e in entries}))
            result = manager.preview(profile)
            self.assertTrue(result["plan"]["lockSha256"])


if __name__ == "__main__":
    unittest.main()
