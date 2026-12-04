import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_combat_probe import hover_item, hp_compromise_targets
from pal4_combat_controls import presentation_projection


class NavigationTests(unittest.TestCase):
    def test_hp_compromise_requires_exact_multi_monster_roster(self):
        monsters=[dict(id=i,current_hp_sp_mp=[100,0,0]) for i in [2593,2564,2564]]
        self.assertEqual(hp_compromise_targets(monsters,[2564,2593,2564],1,True),monsters)
        for ids in ([2593,2564],[2593,2564,2565],[]):
            with self.assertRaisesRegex(ValueError,'unexpected Boss roster'):
                hp_compromise_targets(monsters,ids,1,True)
        with self.assertRaisesRegex(ValueError,'unexpected Boss roster'):
            hp_compromise_targets(monsters,[2593,2564],1)
        with self.assertRaisesRegex(ValueError,'lower actual current HP'):
            hp_compromise_targets(monsters,[2593,2564,2564],100,True)
        self.assertEqual(hp_compromise_targets(monsters[:1],[2592,2593],1),monsters[:1])

    def test_command_userdata_is_part_of_acceptance(self):
        original = dict(actor=1004, panel_presented=True, command_types=list(range(6)))
        old_native = dict(original, command_types=[0]*6)
        self.assertNotEqual(presentation_projection(original), presentation_projection(old_native))

    def test_unresolved_navigation_is_not_replayed(self):
        with tempfile.TemporaryDirectory(dir='H:/PAL4/objs') as folder:
            class Pair:
                calls = 0
                def key(self, *args):
                    self.calls += 1
                    raise TimeoutError('same pending input')
            class Session:
                root = Path(folder)
                pair = Pair()
                def save(self, name, value):
                    (self.root / (name + '.json')).write_text(json.dumps(value))
            observed = dict(original=dict(selector=dict(presented_visible=True, hovered=0,
                rows=[dict(index=1, id=3086, disabled=False)])))
            session = Session()
            with patch('pal4_combat_probe.controls', return_value=observed):
                with self.assertRaises(TimeoutError):
                    hover_item(session, {}, 'property', 3086)
                with self.assertRaisesRegex(ValueError, 'never replay'):
                    hover_item(session, {}, 'property', 3086)
                with self.assertRaisesRegex(ValueError, 'unresolved'):
                    hover_item(session, {}, 'property', 3086, 'second')
            self.assertEqual(session.pair.calls, 1)

    def test_completed_navigation_allows_explicit_new_use_only(self):
        with tempfile.TemporaryDirectory(dir='H:/PAL4/objs') as folder:
            class Session:
                root = Path(folder)
                def save(self, name, value):
                    (self.root / (name + '.json')).write_text(json.dumps(value))
            observed = dict(original=dict(selector=dict(presented_visible=True, hovered=0,
                rows=[dict(index=0, id=3089, disabled=False)])))
            session = Session()
            with patch('pal4_combat_probe.controls', return_value=observed):
                hover_item(session, {}, 'property', 3089)
                hover_item(session, {}, 'property', 3089, 'second')
                with self.assertRaisesRegex(ValueError, 'never replay'):
                    hover_item(session, {}, 'property', 3089, 'second')
                with self.assertRaisesRegex(ValueError, 'local identifier'):
                    hover_item(session, {}, 'property', 3089, '../escape')


if __name__ == '__main__':
    unittest.main()
