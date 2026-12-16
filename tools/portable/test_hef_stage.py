"""HEF context and trace contracts. No game, GPU or window required."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from effect_hef_stage import prepare, report, SAMPLES, TIMES


class StageTest(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.temp = Path(folder.name)
        self.root = self.temp / "batch"
        self.context = self.temp / "contexts.json"
        self.reference = dict(model="WM13", compatible=True, body_hook="hook_LHWeapon")
        self.effects = [
            dict(id="ZLQ-11", kind="particle", state="candidate",
                 example=dict(hands=[self.reference], equipment="琴", role="柳梦璃")),
            dict(id="ZLQ-18", kind="particle", state="unreferenced"),
        ]
        (self.temp / "ZLQ-18.hef").touch()

    def create(self):
        self.context.write_text(json.dumps(dict(schema="pal4-hef-context-v1", effects=self.effects)))
        with patch("effect_hef_stage.generate") as build:
            prepare(self.root, self.temp, self.temp, self.temp, self.context, ["ZLQ-18"])
            self.assertTrue(build.call_args.kwargs["hef"])

    def test_fallback_reference_and_complete_trace(self):
        self.create()
        self.assertEqual((self.root / "stage.txt").read_text(), "96\nZLQ-18 WM13\n")
        original = self.root / "original/ZLQ-18"
        original.mkdir(parents=True)
        (original / "model.txt").write_text("WM13")
        with self.assertRaisesRegex(ValueError, "incomplete"):
            (original / "hooks.tsv").write_text("0\n")
            report(self.root)
        (original / "hooks.tsv").write_text((("1 " * 28) + "\n") * 96)
        (original / "pose.tsv").write_text("".join(
            str(i * 17) + " 0" * 12 + "\n" for i in range(1, 97)))
        log = original / "replay.tsv"
        log.write_text("1 2 3\n" + "".join(
            f"{i*17} 1 2 3 {i*17 if i in SAMPLES else 0}\n" for i in range(1, 97)))
        with patch("effect_sheets.export") as export:
            report(self.root)
            inventory = self.root / "inventory.json"
            export.assert_called_once_with(inventory, self.root, TIMES)
            entry = json.loads(inventory.read_text(encoding="utf-8"))["effects"][0]
            self.assertEqual(entry["type"], "hef")
            self.assertIn("非原配", entry["fixture"])
        log.write_text(log.read_text().replace("17 1 2 3 0\n", "17 1 2 3 17\n", 1))
        with self.assertRaisesRegex(ValueError, "targets"):
            report(self.root)

    def test_incompatible_or_missing_hook_is_not_an_unused_variant(self):
        self.reference["compatible"] = False
        with self.assertRaisesRegex(ValueError, "incompatible"):
            self.create()
        self.effects[1]["state"] = "incompatible"
        with self.assertRaisesRegex(ValueError, "no compatible"):
            self.create()
        self.assertFalse(self.root.exists())


if __name__ == "__main__":
    unittest.main()
