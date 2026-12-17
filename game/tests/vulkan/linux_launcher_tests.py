"""Exercise the installed launcher's path and import rules without opening a window."""
import hashlib
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

repo = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(repo / "game/ports/linux"), str(repo / "tools/portable")]
import launch
import pal4_data_package as package


class LinuxLauncher(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.home = Path(temporary.name)
        self.data = self.home / "user data"
        self.root = self.data / "pal4/resources"
        self.source = self.home / "资源.pal4data"
        env = patch.dict(os.environ, HOME=str(self.home), XDG_DATA_HOME=str(self.data))
        env.start()
        self.addCleanup(env.stop)

    def make_package(self, ui=True, corrupt=False):
        names = [f"gamedata/{s}.cpk" for s in sorted(package.CPKS)]
        names += [f"gamedata/{d}/test.bin" for d in (*package.DIRS, "PALSound")]
        if ui:
            names += [package.UI_PREFIX + name for name in sorted(package.UI_REQUIRED)]
        names.append("save/0.dat")
        digest = hashlib.sha256(b"x").hexdigest()
        manifest = package.HEADER + "\n" + "".join(f"1\t{digest}\t{name}\n" for name in names)
        with zipfile.ZipFile(self.source, "w") as archive:
            archive.writestr(package.MANIFEST, manifest)
            for name in names:
                archive.writestr(name, b"y" if corrupt and name == "save/0.dat" else b"x")

    def test_import_then_use_directory_without_replacing_saves(self):
        self.make_package()
        save = self.data / "pal4/save/0.dat"
        save.parent.mkdir(parents=True)
        save.write_bytes(b"existing")
        with patch.object(os, "execv") as execute:
            for source in (self.source, self.root, self.root / "gamedata"):
                launch.launch([str(source), "--fullscreen"])
                self.assertEqual(execute.call_args.args[1][1:],
                                 ["--data", str(self.root / "gamedata"), "--fullscreen"])
            with self.assertRaises(FileExistsError):
                launch.launch([str(self.source)])
            self.assertEqual(execute.call_count, 3)
        self.assertFalse((self.root / "save").exists())
        self.assertEqual(save.read_bytes(), b"existing")

    def test_incomplete_ui_or_bad_digest_never_published(self):
        for options in (dict(ui=False), dict(corrupt=True)):
            self.make_package(**options)
            with self.assertRaises(ValueError):
                launch.import_package(self.source)
            self.assertFalse(self.root.exists())

    def test_relative_xdg_uses_home_and_ambiguous_input_is_rejected(self):
        self.make_package()
        with patch.dict(os.environ, XDG_DATA_HOME="relative"):
            self.assertEqual(launch.import_package(self.source),
                             self.home / ".local/share/pal4/resources/gamedata")
        with self.assertRaises(ValueError):
            launch.launch([str(self.source), "--data", "other"])


if __name__ == "__main__":
    unittest.main()
