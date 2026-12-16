"""Regression cases for scene evidence and particle-only signal scoring."""
import unittest
from pathlib import Path
from unittest.mock import patch

from PIL import Image

import effect_scene_comparison as scene


class SceneChecks(unittest.TestCase):
    def test_static_background_is_not_a_particle_pass(self):
        bg = Image.new("RGB", (4, 4), (128, 64, 32))
        left, right = bg.copy(), bg.copy()
        left.putpixel((2, 1), (135, 64, 32))
        self.assertGreater(scene.similarity(left, right), .99)
        self.assertEqual(scene.signal_similarity(left, right, bg, bg), 0)
        right.putpixel((2, 1), (121, 64, 32))
        self.assertEqual(scene.signal_similarity(left, right, bg, bg), 0)
        self.assertIsNone(scene.signal_similarity(bg, bg, bg, bg))
        self.assertEqual(scene.signal_similarity(left, left, bg, bg), 1)

    def test_effect_gate_requires_signal_not_only_scene(self):
        bg = Image.new("RGB", (2, 1), (100, 120, 130))
        left, right = bg.copy(), bg.copy()
        left.putpixel((0, 0), (110, 120, 130))
        right.putpixel((0, 0), (108, 120, 130))
        entry = dict(id="OM03", frames=[dict(ms=100, at=102)])
        row = dict(id="OM03", gate="达标", min_rgb=.99)
        with patch.object(scene, "camera_errors", return_value=(6, 0, 0)), \
             patch.object(scene, "rgb", side_effect=[bg, bg, left, right]):
            scene.verify(Path("."), entry, row)
        self.assertEqual(row["gate"], "未达标")
        self.assertEqual(row["scene_min"], .99)
        self.assertEqual((row["signal_min"], row["worst_ms"]), (.8, 102))

    def test_camera_requires_a_live_camera_complete_trace_and_geometry_free_effect(self):
        for trace, tri, cameras, expected in (
            (None, "0", "1", "仅参考"), ((6, 0, 0), "0", "0", "仅参考"),
            ((6, 0, 0), "1", "1", "仅参考"), ((6, 0, 0), "0", "1", "达标"),
        ):
            row = dict(id="CA2", gate="达标", min_rgb=.91, rgb_frames=1, expected=1)
            with patch.object(scene, "camera_errors", return_value=trace):
                scene.verify(Path("."), dict(id="CA2", frames=[dict(tri=tri, cameras=cameras)]), row)
            self.assertEqual(row["gate"], expected)


if __name__ == "__main__":
    unittest.main()
