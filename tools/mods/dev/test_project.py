"""Small isolated contract tests; actual toolchain integration is a separate test."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import project


class ProjectTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.templates = self.root / "templates"
        for name in project.PACKAGES:
            root = self.templates / name
            root.mkdir(parents=True)
            (root / "mod.json").write_text(json.dumps({"id": name}), encoding="utf-8")
            (root / "source.ts").write_text("first\n", encoding="utf-8")
        self.tools = self.root / "tools"
        self.tools.mkdir()
        for name in ("build.py", "compile.cjs", "wasm.py", "sign.cjs", "host", "clang", "key"):
            (self.tools / name).write_text(name, encoding="utf-8")
        self.patches = [patch.object(project, "TEMPLATES", self.templates), patch.object(project, "TOOLS", self.tools),
                        patch.object(project, "run", self.fake_run)]
        for p in self.patches:
            p.start(); self.addCleanup(p.stop)
        self.p = project.Project(self.root / "session", self.root / "workspace",
                                 self.tools / "host", self.tools / "clang", self.tools / "key")

    def fake_run(self, args):
        if str(args[1]) == "plan":
            return {"lockSha256": "lock", "lock": {"order": list(project.PACKAGES)}, "functions": {}}
        package = Path(args[4]); package.write_bytes(b"signed")
        sdk = Path(args[args.index("--sdk") + 1]); sdk.mkdir()
        (sdk / "functions.json").write_text("[]", encoding="utf-8")
        return {"publicKey": "key"}

    def test_drafts_revision_and_cache(self):
        path = "demo.power/source.ts"
        initial = self.p.revision()
        first = self.p.check(initial, {})
        self.assertTrue(self.p.verify(first)["ok"])
        self.assertEqual(first["requiresRestart"], [])
        self.p.draft(path, "draft\n")
        with self.assertRaises(project.ProjectError):
            self.p.check(initial, {path: "other\n"})
        self.assertEqual(self.p.read(path), "first\n")
        second = self.p.check(initial, {path: "draft\n"}, save_draft=True)
        self.assertEqual(set(second["reused"]), {"pal4.base", "demo.cap"})
        self.p.restore(second["revision"], first)
        self.assertEqual(self.p.revision(), initial)
        self.assertEqual(self.p.read(path), "first\n")

    def test_candidate_cache_and_structure(self):
        initial = self.p.revision()
        first = self.p.check(initial, {})
        (Path(first["root"]) / "profile.json").write_text("{}", encoding="utf-8")
        with self.assertRaises(project.ProjectError): self.p.verify(first)
        cache = next((self.p.session / "cache").iterdir())
        (cache / "package.p4mod").write_bytes(b"corrupted")
        second = self.p.check(initial, {})
        self.assertLess(len(second["reused"]), 3)
        path = "demo.power/source.ts"
        changed = self.p.check(initial, {path: "let globalState = 1;\nfirst\n"})
        self.assertIn(path, changed["requiresRestart"])

    def test_external_change_and_corrupt_snapshot(self):
        path = "demo.power/source.ts"
        initial = self.p.revision()
        first = self.p.check(initial, {})
        self.p.draft(path, "draft\n")
        (self.p.workspace / path).write_text("outside\n", encoding="utf-8")
        with self.assertRaises(project.ProjectError) as caught:
            self.p.check(initial, {path: "draft\n"}, save_draft=True)
        self.assertIn("outside", caught.exception.diagnostic["diffs"][path])
        self.p.discard(path)
        (Path(first["sources"]) / path).write_text("tampered\n", encoding="utf-8")
        with self.assertRaises(project.ProjectError):
            self.p.restore(self.p.revision(), first)
        self.assertEqual(self.p.read(path), "outside\n")


if __name__ == "__main__":
    unittest.main()
