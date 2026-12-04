import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_story_fast_forward import input_action, send_story_input


def state(ended=False, page=False):
    row = dict(text='caption', is_type_end=ended, need_change_page=page)
    return dict(sides=dict(original=copy.deepcopy(row), native=copy.deepcopy(row)))


class StoryFastForwardTests(unittest.TestCase):
    def test_three_real_handler_branches(self):
        self.assertEqual(input_action(state(), 'caption'), 'finish-typing')
        self.assertEqual(input_action(state(page=True), 'caption'), 'page')
        self.assertEqual(input_action(state(ended=True), 'caption'), 'ready')

    def test_asymmetric_branch_never_sends_input(self):
        for field in ['is_type_end', 'need_change_page']:
            current = state()
            current['sides']['native'][field] = True
            self.assertEqual(input_action(current, 'caption'), 'wait')
        self.assertEqual(input_action(state(), 'next caption'), 'wait')

    def test_pending_receipt_blocks_replay(self):
        with tempfile.TemporaryDirectory(dir='H:/PAL4/objs') as folder:
            class Pair:
                calls = 0
                def dialogue(self, edit):
                    return state()
                def key(self, *args):
                    self.calls += 1
                    raise TimeoutError('existing request still pending')
            class Session:
                root = Path(folder)
                pair = Pair()
                def save(self, name, value):
                    (self.root / (name + '.json')).write_text(json.dumps(value))
                def check(self, *args, **kwargs):
                    pass
            session = Session()
            with self.assertRaises(TimeoutError):
                send_story_input(session, 'typing', 1, 'caption', 'finish-typing')
            self.assertEqual(json.loads((session.root / 'typing.json').read_text())['phase'], 'prepared')
            with self.assertRaisesRegex(ValueError, 'never replay'):
                send_story_input(session, 'typing', 1, 'caption', 'finish-typing')
            self.assertEqual(session.pair.calls, 1)

    def test_branch_revalidated_before_input(self):
        class Pair:
            def dialogue(self, edit):
                return state(ended=True)
            def key(self, *args):
                raise AssertionError('must not acknowledge the next caption')
        with tempfile.TemporaryDirectory(dir='H:/PAL4/objs') as folder:
            class Session:
                root = Path(folder)
                pair = Pair()
            with self.assertRaisesRegex(RuntimeError, 'no key sent'):
                send_story_input(Session(), 'typing', 1, 'caption', 'finish-typing')


if __name__ == '__main__':
    unittest.main()
