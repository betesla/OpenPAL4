import sys
import copy
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from read_pal4_ui_windows import project_windows
from pal4_combat_controls import presentation_projection
from pal4_presented_ui import projection


def window(address, name, parent=0, visible=True, alpha=1.0, inherit=True):
    return dict(address=address, name=name, parent=parent, visible=visible,
                alpha=alpha, inherits_alpha=inherit)


class PresentationTests(unittest.TestCase):
    def test_presented_caption_and_alpha_are_strict_and_hidden_cache_is_excluded(self):
        rows = [dict(name='ending', text='victory', presented_visible=True, effective_alpha=.5),
                dict(name='cache', presented_visible=False)]
        original = projection(rows)
        self.assertEqual(list(original), ['ending'])
        for key, value in [('text', 'defeat'), ('effective_alpha', 1.)]:
            changed = copy.deepcopy(rows)
            changed[0][key] = value
            self.assertNotEqual(original, projection(changed))
    def selector(self, presented=False):
        return dict(actor=1004, panel_presented=True, command_types=list(range(6)), selector=dict(
            kind='magic', presented_visible=presented, root_visible=True,
            root_attached=False, hovered=0, description='test',
            rows=[dict(index=0, id=3086, text='item', disabled=False)]))

    def test_detached_selector_cache_does_not_change_presented_output(self):
        original = self.selector()
        native = copy.deepcopy(original)
        native['selector'].update(root_visible=False, hovered=-1, rows=[], description='')
        self.assertEqual(presentation_projection(original), presentation_projection(native))

    def test_actual_selector_attachment_is_a_difference(self):
        original, native = self.selector(), self.selector(True)
        self.assertNotEqual(presentation_projection(original), presentation_projection(native))

    def test_command_types_remain_strict_without_a_presented_selector(self):
        original = self.selector()
        native = copy.deepcopy(original)
        native['command_types'][0] = 99
        self.assertNotEqual(presentation_projection(original), presentation_projection(native))

    def test_active_selector_content_and_navigation_remain_strict(self):
        original = self.selector(True)
        for field, value in [('hovered', -1), ('description', 'other'), ('rows', [])]:
            native = copy.deepcopy(original)
            native['selector'][field] = value
            self.assertNotEqual(presentation_projection(original), presentation_projection(native))
        native = copy.deepcopy(original)
        native['selector']['rows'][0]['disabled'] = True
        self.assertNotEqual(presentation_projection(original), presentation_projection(native))

    def test_detached_visible_cache_is_not_presented(self):
        rows = [window(1, 'desktop'), window(2, 'ending'), window(3, 'ending/child', 2)]
        result = project_windows(rows, 1, 'ending')
        self.assertTrue(all(row['effective_visible'] for row in result))
        self.assertTrue(all(not row['presented_visible'] for row in result))
        rows[1]['parent'] = 1
        self.assertTrue(all(row['presented_visible'] for row in project_windows(rows, 1, 'ending')))

    def test_attachment_does_not_override_hidden_parent_or_alpha(self):
        rows = [window(1, 'desktop', alpha=0.5), window(2, 'ending', 1, False, 0.5),
                window(3, 'ending/child', 2)]
        for row in project_windows(rows, 1, 'ending'):
            self.assertTrue(row['attached_to_gui_sheet'])
            self.assertFalse(row['presented_visible'])
            self.assertEqual(row['effective_alpha'], 0.25)

    def test_sheet_itself_and_absent_sheet(self):
        rows = [window(1, 'desktop')]
        self.assertTrue(project_windows(rows, 1, '')[0]['presented_visible'])
        self.assertFalse(project_windows(rows, 0, '')[0]['presented_visible'])

    def test_invalid_sheet_and_cycles_fail(self):
        with self.assertRaises(ValueError):
            project_windows([window(1, 'desktop')], 2, '')
        with self.assertRaises(ValueError):
            project_windows([window(1, 'desktop'), window(2, 'ending', 3),
                             window(3, 'ending/child', 2)], 1, 'ending')


if __name__ == '__main__':
    unittest.main()
