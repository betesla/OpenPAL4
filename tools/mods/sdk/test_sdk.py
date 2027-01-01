"""Offline archive contract; no native host or game required."""
import json
from pathlib import Path
import tempfile
import unittest
import zipfile
import assemble
import matrix


class SdkTests(unittest.TestCase):
    def test_reproducible_and_corruption_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); ts = root / "typescript"; ts.mkdir()
            (ts / "package.json").write_text(json.dumps({"name":"typescript", "version":"5.9.3"}), encoding="utf-8")
            (ts / "LICENSE.txt").write_text("fixture", encoding="utf-8")
            (ts / "lib").mkdir()
            for item in ("typescript.js", "lib.es2020.d.ts"):
                (ts / "lib" / item).write_text("fixture", encoding="utf-8")
            (ts / "do-not-include.pem").write_text("fixture", encoding="utf-8")
            first = root / "a.zip"; second = root / "b.zip"
            a = assemble.assemble(first, ts); b = assemble.assemble(second, ts)
            self.assertEqual(a["sha256"], b["sha256"])
            self.assertEqual(assemble.verify(first)["sha256"], a["sha256"])
            with zipfile.ZipFile(first) as archive:
                names = archive.namelist()
                self.assertFalse(any("do-not-include" in n or n.startswith("samples/shader/") for n in names))
                self.assertEqual(len(json.loads(archive.read("samples/index.json"))), 29)
                editor = json.loads(archive.read("sdk-manifest.json"))["editor"]
                for name in ("studio.py", "protocol.py", "session.py", "iteration.py", "crosscheck.py",
                             "visual_android.py", "player.py", "engine_sdk.py", "evidence.py"):
                    self.assertIn(editor+"/"+name, names)
                self.assertIn(b"runtime.crosscheck", archive.read(editor+"/protocol.py"))
                for name in ("combat/live.py", "combat/verify.py", "ports/p10/replay.py",
                             "ports/android_game/replay.py", "library/tests/compare_battle.py"):
                    self.assertIn(assemble.PREVIEW+name, names)
                for name in assemble.ROUTES:
                    self.assertIn("preview/"+assemble.ROUTE_DIR+name, names)
                self.assertEqual(archive.read(assemble.PREVIEW+"build.py"), archive.read("tools/build.py"))
                self.assertEqual(archive.read(assemble.PREVIEW+"combat/pal4.base/mod.json"),
                                 archive.read("samples/combat/pal4.base/mod.json"))
                self.assertFalse(any(n.lower().endswith((".dat", ".p4mod", ".pem", ".apk", ".dll"))
                                     for n in names if n.startswith("preview/")))
                self.assertIn(b"@pal4-forward", archive.read("samples/combat/pal4.base/content/forward.frag"))
                self.assertIn(b"@pal4 stage=", archive.read("samples/render/demo.wet/shaders/wet.glsl"))
                for path in ("reference/VK-MOD目录核对快照.json",):
                    archive.extract(path, root)
            _, cases, groups, packs = matrix.catalog(root)
            self.assertEqual((len(cases),len(groups),len(packs),len(matrix.CROSS)),(44,8,3,12))
            self.assertEqual(matrix.select(["M11","M10","M42"],"parallel",groups)["providers"],
                             {"camera.writer":"matrix.m10"})
            self.assertEqual(matrix.select(["M16","M17"],"",groups,1)["resources"],
                             {"movie/dream":"matrix.m17"})
            with zipfile.ZipFile(first, "a") as archive: archive.writestr("../bad", b"bad")
            with self.assertRaises(ValueError): assemble.verify(first)


if __name__ == "__main__": unittest.main()
