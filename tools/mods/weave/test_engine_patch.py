import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import engine_patch


def git(cwd, *args, **kwargs):
    return subprocess.run(["git", "-C", str(cwd), *args], check=True, capture_output=True, **kwargs).stdout


class PatchTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name);self.repo=self.root/"source";self.repo.mkdir()
        git(self.repo,"init","-q");git(self.repo,"config","user.email","local@example.invalid");git(self.repo,"config","user.name","Local Test")
        (self.repo/"code.txt").write_text("old\n",encoding="utf-8")
        git(self.repo,"add","code.txt");git(self.repo,"commit","-qm","initial")
        self.commit=git(self.repo,"rev-parse","HEAD").decode().strip()
        (self.repo/"code.txt").write_text("new\n",encoding="utf-8")
        self.raw=git(self.repo,"diff","--binary")
        git(self.repo,"checkout","--","code.txt")
        self.patch=self.root/"change.patch";self.patch.write_bytes(self.raw)
        self.sha=hashlib.sha256(self.raw).hexdigest();self.output=self.root/"result"
    def invoke(self, **kwargs):
        values=dict(repo=self.repo,commit=self.commit,patch=self.patch,sha256=self.sha,output=self.output)
        values.update(kwargs);return engine_patch.apply(**values)
    def worktrees(self): return git(self.repo,"worktree","list","--porcelain").decode()
    def test_success_detached_and_source_preserved(self):
        result=self.invoke();self.assertEqual(result["commit"],self.commit)
        self.assertEqual((self.output/"code.txt").read_text(),"new\n")
        self.assertEqual((self.repo/"code.txt").read_text(),"old\n")
        detached=subprocess.run(["git","-C",str(self.output),"symbolic-ref","-q","HEAD"],capture_output=True)
        self.assertNotEqual(detached.returncode,0)
    def test_invalid_hash_and_existing_worktree_rejected(self):
        with self.assertRaises(engine_patch.PatchError):self.invoke(sha256="0"*64)
        with self.assertRaises(engine_patch.PatchError):self.invoke(output=self.repo/"nested")
        self.assertFalse(self.output.exists());self.assertEqual(self.worktrees().count("worktree "),1)
    def test_invalid_patch_cleans_registration_and_output(self):
        self.patch.write_bytes(b"not a patch\n")
        with self.assertRaises(engine_patch.PatchError):self.invoke(sha256=hashlib.sha256(self.patch.read_bytes()).hexdigest())
        self.assertFalse(self.output.exists());self.assertEqual(self.worktrees().count("worktree "),1)
        self.assertFalse(any(p.name.startswith(".pal4-patch-") for p in self.root.iterdir()))
    def test_existing_output_is_never_touched(self):
        self.output.mkdir();marker=self.output/"keep";marker.write_text("safe")
        with self.assertRaises(engine_patch.PatchError):self.invoke()
        self.assertEqual(marker.read_text(),"safe")
    def test_checkout_hook_never_runs(self):
        hooks=self.repo/".git"/"hooks";marker=self.root/"hook-ran"
        script=hooks/"post-checkout";script.write_text("#!/bin/sh\nprintf x > '"+marker.as_posix()+"'\n");script.chmod(0o755)
        self.invoke();self.assertFalse(marker.exists())


if __name__=="__main__":unittest.main()
