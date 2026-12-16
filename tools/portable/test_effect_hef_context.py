"""Synthetic HEF attachment checks and optional original CPK integration test."""
import os
from pathlib import Path
import struct
import unittest

if __package__:
    from . import effect_hef_context as hef
    from .pal4_original_cpks import ORIGINAL_CPK_SHA256
else:
    import effect_hef_context as hef
    from pal4_original_cpks import ORIGINAL_CPK_SHA256


def chunk(tag, data):
    return struct.pack("<III", tag, len(data), 0) + data


def weapon(index=0, skin=False):
    user = struct.pack("<II", 1, 5) + b"name\0" + struct.pack("<III", 3, 1, 12) + b"hook_effect\0"
    extensions = chunk(0x11f, user) + (chunk(0x116, b"") if skin else b"")
    geometry = chunk(1, struct.pack("<IIII", 0, 0, 77, 1)) + chunk(3, extensions)
    atomic = chunk(0x14, chunk(1, struct.pack("<II", 9, index)))
    return chunk(0x10, chunk(0xe, b"hook_hand\0") + chunk(0x1a, chunk(0xf, geometry)) + atomic)


class HefContextTest(unittest.TestCase):
    def test_atomic_not_frame_text(self):
        hooks = hef.weapon_hooks(weapon())
        self.assertEqual(hooks, {"hook_effect": dict(atomic=0, geometry=0, frame=9,
                                                   vertices=77, skinned=False)})
        self.assertFalse(hef.compatible(hooks, "particle"))
        self.assertTrue(hef.compatible(dict(hooks, hook_hand={}), "particle"))
        self.assertFalse(hef.compatible(dict(hef.weapon_hooks(weapon(skin=True)), hook_hand={}), "particle"))
        self.assertFalse(hef.compatible(dict(hook_hand={}, hook_effect=dict(vertices=0)), "particle"))
        for invalid in (weapon(index=1), weapon()[:-1]):
            with self.assertRaises(ValueError):
                hef.weapon_hooks(invalid)

    def test_dual_hands_and_recipe_constraints(self):
        w = dict(TYPE=1, ID=3539, EA_NAME="dual", EA_MODEL="unused", EA_EF1="DG-17",
                 EA_LHAND="left", EA_RHAND="right", EA_TEXTURE="texture",
                 EA_LING_CAPACITY=2, EA_SKILL_ID=0)
        for index, (field, _) in enumerate(hef.ROLES):
            w[field] = int(index == 1)
        roles = {1002: dict(ROLE_ID=1002, RA_NAME="role", RA_MODEL="body")}
        hooks = dict(hook_hand={}, hook_blade_a={}, hook_blade_b={},
                     hook_effect=dict(vertices=9, skinned=False))
        models = dict(left=hooks, right=dict(hooks, hook_blade_c={}))
        p = dict(TYPE=2, ID=8161, PRA_NAME="recipe", PRA_NEED_MAGIC=2, PRA_SKILL_ID=7,
                 PRA_EF2="", PRA_EF3="ZLS-27_1", PRA_EF4="", EET_DSWORD=1)
        direct, enchant = list(hef.routes([w], [p], roles, models))
        self.assertFalse(direct[1]["contexts"][0]["ready"])  # incomplete secondary blade pair
        self.assertEqual(enchant[0], "ZLS-27_1")
        context, = enchant[1]["contexts"]
        self.assertTrue(context["ready"])
        self.assertEqual([hand["model"] for hand in context["hands"]], ["left", "right"])
        for changes in (dict(EA_LING_CAPACITY=1), dict(EA_SKILL_ID=7), dict(TYPE=0)):
            route = dict(hef.routes([dict(w, **changes)], [p], roles, models))
            self.assertEqual(route["ZLS-27_1"]["contexts"], [])

    @unittest.skipUnless(os.getenv("PAL4_ORIGINAL_GAMEDATA") and os.getenv("PAL4_CPK_UNPACKER"),
                         "requires original archive directory and unpacker")
    def test_original(self):
        result = hef.from_archives(Path(os.environ["PAL4_ORIGINAL_GAMEDATA"]),
                                   Path(os.environ["PAL4_CPK_UNPACKER"]))
        for name, digest in result["archives"].items():
            self.assertEqual(digest, ORIGINAL_CPK_SHA256["gamedata/" + name.lower()])
        self.assertEqual(result["profiles"], dict(strip=25, particle=75))
        self.assertEqual(result["states"], dict(candidate=96, unreferenced=4))
        self.assertEqual(result["missing"], [])
        self.assertEqual({item["id"] for item in result["effects"] if not item["routes"]},
                         {"ZLS-18", "ZLS-20", "ZLQ-18", "ZLQ-20"})
        self.assertEqual(result["models"]["WT25"]["hook_effect"]["vertices"], 77)
        self.assertEqual(result["models"]["WL18"]["hook_effect"]["vertices"], 89)


if __name__ == "__main__":
    unittest.main()
