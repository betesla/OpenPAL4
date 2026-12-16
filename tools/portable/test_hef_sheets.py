"""Small HEF capture and strict scoring integration test."""
import json
import tempfile
import unittest
from pathlib import Path
from PIL import Image
from effect_sheets import export


class HefSheetsTest(unittest.TestCase):
    def test_hef_capture_and_inventory_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            inv = root / "inventory.json"
            inv.write_text(json.dumps({"effects": [
                {"id": "ZL-01", "type": "hef", "file": "ZL-01.hef", "fixture": "固定剑轨迹"},
                {"id": "ZL-02", "type": "hef", "file": "ZL-02.hef"},
            ]}, ensure_ascii=False), encoding="utf-8")
            original, vk = root / "original/ZL-01", root / "vk/ZL-01"
            original.mkdir(parents=True)
            vk.mkdir(parents=True)
            image = Image.new("RGB", (8, 8))
            image.putpixel((1, 1), (255, 80, 0))
            image.save(original / "17.png")
            image.save(vk / "17.bmp")
            (original / "timing.json").write_text('{"17":17}')
            (original / "replay.tsv").write_text("1 2 3\n17 117 11 2 17\n")
            (vk / "rng.tsv").write_text("ms\tcrt\trange\ttarget\n17\t11\t2\t17\n")
            (root / "vk/capture.tsv").write_text("stem\tms\tstatus\ttriangles\terror\nZL-01\t17\tvisible\t4\t\n")
            export(inv, root, (17,))
            rows = json.loads((root / "metrics.json").read_text(encoding="utf-8"))
            self.assertEqual(len(rows), 1)
            self.assertEqual((rows[0]["type"], rows[0]["fixture"], rows[0]["gate"]), ("hef", "固定剑轨迹", "达标"))
            page = (root / "index.html").read_text(encoding="utf-8")
            self.assertIn('"id":"ZL-02"', page)
            self.assertIn('"fixture":"固定剑轨迹"', page)
            self.assertIn("tab(initial?.kind||", page)
            self.assertTrue((root / "sheets/ZL-01.png").exists())


if __name__ == "__main__":
    unittest.main()
