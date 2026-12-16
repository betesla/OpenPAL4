"""HEF and EFT progress integration without game assets or a graphics device."""
import json
import tempfile
import unittest
from pathlib import Path

from effect_progress import progress, render


class HefProgressTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.inventory = self.root / "inventory.json"
        self.inventory.write_text(json.dumps({"effects": [
            {"id": "A", "file": "A.eft", "type": "eft"},
            {"id": "A", "file": "A.hef", "type": "hef"},
            {"id": "B", "file": "B.hef", "type": "hef"},
        ]}), encoding="utf-8")
        self.ledger = self.root / "ledger.csv"
        self.ledger.write_text("file,issue,status,evidence\n", encoding="utf-8")
        self.context = self.root / "context.json"
        self.context.write_text(json.dumps({"schema": "pal4-hef-context-v1", "effects": [
            {"id": "A", "state": "unreferenced", "routes": []},
            {"id": "B", "state": "candidate", "routes": [], "example": {"role": "天河", "equipment": "剑"}},
        ]}, ensure_ascii=False), encoding="utf-8")

    def batch(self, name, rows):
        folder = self.root / name
        folder.mkdir()
        (folder / "metrics.json").write_text(json.dumps(rows, ensure_ascii=False), encoding="utf-8")
        return folder

    def rows(self, batches):
        return {r[0]: r for r in progress(self.inventory, self.ledger, batches, self.context)}

    def test_capture_type_retake_and_static_context(self):
        first = self.batch("first", [
            {"id": "A", "gate": "达标", "category": "有共同可见帧", "min_rgb": 1},
            {"id": "A", "type": "hef", "gate": "未达标", "category": "有共同可见帧",
             "min_rgb": .6, "worst_ms": 300, "fixture": "固定剑与挥动轨迹", "synced": 2, "rgb_frames": 2, "samples": 2, "expected": 2},
        ])
        partial = self.batch("partial", [
            {"id": "A", "type": "hef", "gate": "仅参考", "category": "缺帧", "fixture": "重拍"},
        ])
        result = self.rows([first, partial])
        self.assertEqual(result["A.eft"][1:3], ("已达标", "达标"))
        self.assertEqual(result["A.hef"][1:3], ("待修复", "未达标"))
        self.assertEqual(result["A.hef"][5], "有共同可见帧")
        self.assertIn("无装备或配方引用", result["A.hef"][6])
        self.assertIn("固定剑与挥动轨迹", result["A.hef"][6])
        self.assertIn("最低帧 300 ms", result["A.hef"][6])
        self.assertIn("/first/index.html#A", result["A.hef"][7])
        self.assertEqual(result["B.hef"][1:3], ("待挂接", "未同步"))
        self.assertEqual(result["B.hef"][5], "已有候选，未实拍")
        new = self.batch("new", [{"id": "A", "type": "hef", "gate": "达标",
                                  "category": "有共同可见帧", "min_rgb": .95, "fixture": "剑",
                                  "samples": 2, "expected": 2, "synced": 2, "rgb_frames": 2}])
        self.assertEqual(self.rows([first, partial, new])["A.hef"][1:3], ("已达标", "达标"))

    def test_separate_stats_and_unknown_type(self):
        source = self.batch("source", [
            {"id": "A", "gate": "达标"},
            {"id": "A", "type": "hef", "gate": "未达标", "min_rgb": .5,
             "samples": 2, "expected": 2, "synced": 2, "rgb_frames": 2},
        ])
        rows = list(self.rows([source]).values())
        out = self.root / "out"
        render(rows, out)
        html = (out / "progress.html").read_text(encoding="utf-8")
        self.assertIn("独立特效 EFT：1 / 1", html)
        self.assertIn("装备挂接 HEF：1 / 2", html)
        bad = self.batch("bad", [{"id": "A", "type": "unknown"}])
        with self.assertRaises(ValueError):
            self.rows([bad])


if __name__ == "__main__":
    unittest.main()
