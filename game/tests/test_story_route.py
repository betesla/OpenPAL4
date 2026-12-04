import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_story_route import current_caption, plan_to_boundary, unnumbered_dialogue


class StoryRouteTests(unittest.TestCase):
    def test_empty_caption_is_a_boundary_and_retains_its_source_identity(self):
        route = self.plan('void f(){giTalk("甲","10");\ngiTalk("停顿","");giTalk("乙","12");}')
        self.assertEqual(route['captions'], [10])
        self.assertEqual(route['boundary']['kind'], 'unnumbered-dialogue')
        literal = unnumbered_dialogue(self.script, 10, 12)
        self.assertEqual((literal['text'], literal['caption_id'], literal['line']), ('停顿', '', 2))
        self.assertEqual(literal['marker'], 'route-line-2')
        self.assertNotIn('11', literal['marker'])

    def test_unnumbered_anchors_reject_ambiguity_control_flow_and_other_talks(self):
        for gap in ['giTalk(dynamic, "");', 'giTalk("甲", "11");',
                    'giTalk("甲", "");giTalk("乙", "");',
                    'if(flag){giTalk("甲", "");}', 'giTalk("甲", "");return;',
                    'giTalk("甲", "");giStartCombat();']:
            with self.subTest(gap=gap):
                self.script.write_text('giTalk("始","10");'+gap+'giTalk("终","12");', encoding='gbk')
                with self.assertRaises(ValueError):
                    unnumbered_dialogue(self.script, 10, 12)
        self.script.write_text('giTalk("始","10");giTalk("甲", "");giTalk("终","12");giTalk("重复","10");', encoding='gbk')
        with self.assertRaisesRegex(ValueError, 'unique'):
            unnumbered_dialogue(self.script, 10, 12)

    def test_unnumbered_talk_ignores_comment_decoys(self):
        self.script.write_text('giTalk("始","10"); // giTalk("假", "");\n'
                               'giTalk("真", "");giTalk("终","12");', encoding='gbk')
        self.assertEqual(unnumbered_dialogue(self.script, 10, 12)['text'], '真')

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix='story-route-', dir='H:/PAL4/objs')
        self.addCleanup(self.directory.cleanup)
        self.script = Path(self.directory.name) / 'route.cs'

    def plan(self, body):
        self.script.write_text(body, encoding='gbk')
        return plan_to_boundary(self.script, 10)

    def test_stops_before_control_flow_and_interactive_callbacks(self):
        for boundary in ['if (flag)', 'while (flag)', 'return', 'giStartCombat()',
                         'giSelectDialogAddItem("选项")', 'giArenaLoad("M01")',
                         'giPlayerUnLock()', 'func2002()', 'giUnknownCallback()',
                         'giTimeScript("timer")', 'giShowTutorial(1)']:
            with self.subTest(boundary=boundary):
                route = self.plan('void f(){giTalk("甲","10");giWait(1);'
                                  'giTalk("乙","11");' + boundary + ';'
                                  'giTalk("丙","12");}')
                self.assertEqual(route['captions'], [10, 11])
                self.assertEqual(route['until_caption'], 11)
                self.assertTrue(route['target_left_unacknowledged'])

    def test_resolve_current_text_ignores_comment_and_rejects_ambiguity(self):
        state = dict(sides={side: dict(text='甲') for side in ('original', 'native')})
        self.plan('// giTalk("甲","99");\ngiTalk("甲","10");giTalk("乙","11");')
        self.assertEqual(current_caption(self.script, state), 10)
        self.plan('giTalk("甲","10");giTalk("甲","11");')
        with self.assertRaisesRegex(ValueError, 'exactly one'):
            current_caption(self.script, state)
        state['sides']['native']['text'] = '乙'
        with self.assertRaisesRegex(ValueError, 'differs'):
            current_caption(self.script, state)
        state['sides'].pop('native')
        with self.assertRaisesRegex(ValueError, 'both game sides'):
            current_caption(self.script, state)

    def test_reviewed_npc_run_and_emotion_retain_the_next_party_boundary(self):
        route = self.plan('void f(){giTalk("甲","10");'
                          'giNpcRunTo("MN004",-724.1,24.3,39.1,true);'
                          'giNpcSetEmotion("MN001","216_zc");'
                          'giTalk("乙","11");giPlayerInTeam(2,false);'
                          'giTalk("丙","12");}')
        self.assertEqual(route['captions'], [10, 11])
        self.assertEqual(route['boundary']['token'], 'giPlayerInTeam')

    def test_comments_strings_and_enclosing_guard_do_not_create_false_routes(self):
        route = self.plan('void f(){if(flag){\n'
                          '// giTalk("伪","10"); if(x) giStartCombat();\n'
                          'giTalk("甲 if } // giStartCombat()","10");\n'
                          '/* giArenaLoad(); } */giCameraRunSingle("001", true);\n'
                          'giTalk("乙","11");}\ngiTalk("丙","12");}')
        self.assertEqual(route['captions'], [10, 11])
        self.assertEqual(route['boundary'], dict(kind='control-flow', token='}', line=5))

    def test_noncontiguous_or_repeated_caption_is_a_boundary(self):
        for next_caption in [10, 12]:
            if next_caption == 10:
                with self.assertRaisesRegex(ValueError, 'exactly once'):
                    self.plan('giTalk("甲","10");giTalk("乙","10");')
            else:
                route = self.plan('giTalk("甲","10");giTalk("乙","12");')
                self.assertEqual(route['until_caption'], 10)
                self.assertEqual(route['boundary']['kind'], 'noncontiguous-caption')

    def test_conditional_expression_or_nested_unknown_call_stops(self):
        for expression in ['flag ? 1 : 2', 'flag && other', 'unknown()']:
            route = self.plan('giTalk("甲","10");giWait(' + expression + ');'
                              'giTalk("乙","11");')
            self.assertEqual(route['until_caption'], 10)

    def test_unrelated_dynamic_dialogue_does_not_block_a_literal_route(self):
        route = self.plan('void f(){giTalk("甲","10");giStartCombat();}'
                          'void g(){giTalk(dynamic_text, dynamic_id);}')
        self.assertEqual(route['until_caption'], 10)
        with self.assertRaisesRegex(ValueError, 'unsupported giTalk'):
            self.plan('giTalk("甲","10");giTalk(dynamic_text, dynamic_id);')

    def test_plan_only_needs_no_live_identities_or_cli(self):
        self.plan('giTalk("甲","10");giStartCombat();')
        tools = Path(__file__).resolve().parents[1] / 'tools'
        result = subprocess.run([sys.executable, str(tools / 'pal4_compare_mainline.py'),
            '--root', str(self.script.parent / 'no-session'), '--cli', 'absent.exe',
            'fast-forward-branch', '--script', str(self.script), '--first', '10',
            '--plan-only'], capture_output=True, text=True, encoding='utf-8',
            env={**os.environ, 'PYTHONIOENCODING': 'utf-8'})
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)['boundary']['token'], 'giStartCombat')
        self.assertFalse((self.script.parent / 'no-session').exists())

    def test_preview_and_resume_require_explicit_first_before_opening_session(self):
        self.plan('giTalk("甲","10");giStartCombat();')
        tools = Path(__file__).resolve().parents[1] / 'tools'
        for option in ['--plan-only', '--resume']:
            result = subprocess.run([sys.executable, str(tools / 'pal4_compare_mainline.py'),
                '--root', str(self.script.parent / 'no-session'), '--cli', 'absent.exe',
                'fast-forward-branch', '--script', str(self.script), option],
                capture_output=True, text=True, encoding='utf-8')
            self.assertEqual(result.returncode, 2, result.stderr)
            self.assertIn('require --first', result.stderr)
            self.assertFalse((self.script.parent / 'no-session').exists())


if __name__ == '__main__':
    unittest.main()
