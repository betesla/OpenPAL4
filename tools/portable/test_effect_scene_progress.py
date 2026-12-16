"""Independent and in-scene effect progress stay distinct."""
import json
import tempfile
import unittest
from pathlib import Path
from effect_progress import progress, render


class SceneProgressTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.inventory = self.root / "inventory.json"
        self.inventory.write_text(json.dumps({"effects": [
            {"id": "CA1", "file": "CA1.eft", "type": "eft"},
            {"id": "A", "file": "A.eft", "type": "eft"},
            {"id": "A", "file": "A.hef", "type": "hef"},
        ]}))
        self.ledger = self.root / "ledger.csv"
        self.ledger.write_text("file,issue,status,evidence\nCA1.eft,镜头,仅镜头,历史说明\n", encoding="utf-8")

    def batch(self, name, rows):
        path = self.root / name
        path.mkdir()
        (path / "metrics.json").write_text(json.dumps(rows, ensure_ascii=False), encoding="utf-8")
        return path

    def measurement(self, **extra):
        return {"id": "CA1", "scene": "CombatWorld/M01", "scene_note": "战斗场景",
                "gate": "达标", "min_rgb": .95, "expected": 2, "samples": 2,
                "synced": 2, "rgb_frames": 2, **extra}

    def test_scene_does_not_overwrite_independent(self):
        old = self.batch("old", [{"id": "CA1", "gate": "仅参考", "min_rgb": .8}])
        scene = self.batch("scene", [self.measurement()])
        rows = progress(self.inventory, self.ledger, [old, scene])
        row = {r[0]: r for r in rows}["CA1.eft"]
        self.assertEqual(row[1:4], ("已达标", "仅参考", "80.00%"))
        self.assertIn("历史说明", row[6])
        self.assertIn("CombatWorld/M01：达标", row[6])
        self.assertIn("战斗场景", row[6])
        self.assertIn("/old/index.html#CA1", row[7])
        out = self.root / "out"
        out.mkdir()
        (out / "scenes.html").write_text("")
        render(rows, out)
        page = (out / "progress.html").read_text(encoding="utf-8")
        self.assertIn("1 / 42", page)
        self.assertIn('href="scenes.html"', page)
        self.assertIn("独立特效 EFT：0 / 2", page)
        self.assertIn("装备挂接 HEF：0 / 1", page)

    def test_incomplete_does_not_pass_or_replace_complete_and_real_failure(self):
        bad = self.batch("bad", [self.measurement(synced=1)])
        row = {r[0]: r for r in progress(self.inventory, self.ledger, [bad])}["CA1.eft"]
        self.assertEqual(row[1], "仅镜头")
        self.assertIn("实景 CombatWorld/M01：仅参考", row[6])
        passed = self.batch("passed", [self.measurement()])
        incomplete = self.batch("incomplete", [self.measurement(samples=1)])
        rows = progress(self.inventory, self.ledger, [passed, incomplete])
        self.assertEqual({r[0]: r for r in rows}["CA1.eft"][1], "已达标")
        fail = self.batch("fail", [self.measurement(min_rgb=.5, worst_ms=300)])
        row = {r[0]: r for r in progress(self.inventory, self.ledger, [passed, fail])}["CA1.eft"]
        self.assertEqual(row[1], "待修复")
        self.assertIn("最低帧 300 ms", row[6])


if __name__ == "__main__":
    unittest.main()
