import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from audit_pal4_numerical_coverage import audit_run, source_catalog


class CoverageAuditTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.catalog = {10: [dict(script='Q01', text='实际对白', line=1)]}
        self.row = dict(caption=10, frame=7, state=dict(text_equal=True,
            same_page_state=True, ready=True,
            sides={s: dict(text='实际对白') for s in ('original', 'native')}))

    def write(self, *, phase='complete', label='caption-10', differences=None):
        (self.root / 'numerical-checks.jsonl').write_text(json.dumps(dict(
            label=label, frame=7, differences=differences or [])) + '\n', encoding='utf-8')
        (self.root / 'fast-forward-10-10.json').write_text(json.dumps(dict(
            phase=phase, rows=[self.row])), encoding='utf-8')

    def test_requires_source_and_same_frame_caption_checkpoint(self):
        self.write()
        result = audit_run(self.root, self.catalog)
        self.assertEqual(len(result['observations']), 1)
        self.assertTrue(result['dialogue_ranges'][0]['verified_complete_range'])
        self.write(label='unrelated-check')
        self.assertEqual(audit_run(self.root, self.catalog)['observations'], [])
        self.write()
        changed = {10: [dict(script='Q01', text='另一版本对白', line=1)]}
        self.assertEqual(audit_run(self.root, changed)['observations'], [])

    def test_failed_phase_can_prove_observation_but_not_completed_range(self):
        self.write(phase='failed')
        result = audit_run(self.root, self.catalog)
        self.assertEqual(len(result['observations']), 1)
        self.assertFalse(result['dialogue_ranges'][0]['verified_complete_range'])

    def test_numeric_fork_or_unready_dialogue_is_not_accepted(self):
        self.write(differences=[dict(field='position')])
        self.assertEqual(audit_run(self.root, self.catalog)['observations'], [])
        self.row['state']['ready'] = False
        self.write()
        self.assertEqual(audit_run(self.root, self.catalog)['observations'], [])

    def test_script_ambiguity_is_not_guessed(self):
        self.write()
        self.catalog[10].append(dict(script='Q02', text='实际对白', line=20))
        result = audit_run(self.root, self.catalog)
        self.assertEqual(result['observations'], [])
        self.assertIn('ambiguous', result['rejected_dialogue_rows'][0]['reason'])

    def test_catalog_ignores_commented_calls_and_retains_unnumbered_gap(self):
        (self.root / 'Q01.cs').write_bytes(('// giTalk("假的", "999");\n'
            'void f(){giTalk("实际对白", "10");giTalk("停顿", "");}').encode('gbk'))
        scripts, captions = source_catalog(self.root)
        self.assertEqual(scripts['Q01']['numbered_ids'], [10])
        self.assertEqual(scripts['Q01']['unnumbered_calls'], 1)
        self.assertNotIn(999, captions)


if __name__ == '__main__':
    unittest.main()
