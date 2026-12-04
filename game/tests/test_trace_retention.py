import gzip
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_trace_retention import IncrementalCrtArchive, digest, share_duplicate


def window(start, count=3):
    return dict(enabled=True, generator='crt', retention='recent', capacity=3,
                count=count, dropped=start, start_sequence=start,
                next_sequence=start + count,
                input_control=dict(mode='fixed', value=16384),
                records=[dict(sequence=i, full_sequence=i, kind=0, value=i,
                              returned_value=16384) for i in range(start, start + count)])


class TraceRetentionTests(unittest.TestCase):
    def test_duplicate_paths_and_content_survive(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            a, b = root / 'a.json', root / 'b.json'
            a.write_bytes(b'actual trace'); b.write_bytes(a.read_bytes())
            self.assertEqual(share_duplicate(a, b, digest(a)), 12)
            self.assertTrue(a.samefile(b))
            self.assertEqual(b.read_bytes(), b'actual trace')
            b.unlink()
            self.assertEqual(a.read_bytes(), b'actual trace')

    def test_equal_length_different_content_is_never_replaced(self):
        with tempfile.TemporaryDirectory() as name:
            a, b = Path(name) / 'a', Path(name) / 'b'
            a.write_bytes(b'abc'); b.write_bytes(b'abd')
            with self.assertRaises(ValueError):
                share_duplicate(a, b, digest(a))
            self.assertEqual(b.read_bytes(), b'abd')

    def test_link_failure_restores_original(self):
        with tempfile.TemporaryDirectory() as name:
            a, b = Path(name) / 'a', Path(name) / 'b'
            a.write_bytes(b'trace'); b.write_bytes(b'trace')
            with patch('pal4_trace_retention.os.link', side_effect=OSError('test failure')):
                with self.assertRaises(OSError):
                    share_duplicate(a, b, digest(a))
            self.assertEqual(b.read_bytes(), b'trace')
            self.assertEqual(sorted(p.name for p in Path(name).iterdir()), ['a', 'b'])

    def test_overlapping_windows_are_incremental_across_restart(self):
        with tempfile.TemporaryDirectory() as name:
            store = IncrementalCrtArchive(name, 'native-42')
            original = window(5)
            self.assertEqual(store.append(original, 5)['new_records'], 3)
            self.assertEqual(original, window(5))
            store = IncrementalCrtArchive(name, 'native-42')
            self.assertEqual(store.append(window(7))['new_records'], 2)
            self.assertEqual(store.append(window(7))['new_records'], 0)
            index = json.loads(store.state_path.read_text())
            rows = []
            for chunk in index['chunks']:
                with gzip.open(store.directory / chunk['file'], 'rt') as stream:
                    document = json.load(stream)
                self.assertEqual(document['metadata']['input_control'], original['input_control'])
                rows.extend(document['records'])
            self.assertEqual([r['sequence'] for r in rows], list(range(5, 10)))
            self.assertTrue(all(row['returned_value'] == 16384 for row in rows))
            self.assertEqual(list(store.records()), rows)

    def test_first_cursor_and_gap_are_not_guessed(self):
        with tempfile.TemporaryDirectory() as name:
            store = IncrementalCrtArchive(name, 'original-42')
            with self.assertRaises(ValueError):
                store.append(window(5))
            store.append(window(5), 5)
            before = store.state_path.read_bytes()
            with self.assertRaises(ValueError):
                store.append(window(9))
            self.assertEqual(store.state_path.read_bytes(), before)

    def test_quota_keeps_previous_records_and_cursor(self):
        with tempfile.TemporaryDirectory() as name:
            store = IncrementalCrtArchive(name, 'original-42')
            store.append(window(5), 5)
            before = store.state_path.read_bytes()
            files = sorted(p.name for p in store.directory.iterdir())
            store.max_bytes = 1
            with self.assertRaisesRegex(ValueError, 'quota'):
                store.append(window(7))
            self.assertEqual(store.state_path.read_bytes(), before)
            self.assertEqual(sorted(p.name for p in store.directory.iterdir()), files)

    def test_index_write_failure_does_not_lose_existing_or_new_chunk(self):
        with tempfile.TemporaryDirectory() as name:
            store = IncrementalCrtArchive(name, 'native-42')
            store.append(window(5), 5)
            before = store.state_path.read_bytes()
            with patch('pal4_trace_retention.os.replace', side_effect=OSError('test failure')):
                with self.assertRaises(OSError):
                    store.append(window(7))
            self.assertEqual(store.state_path.read_bytes(), before)
            self.assertTrue((store.directory / '8-10.json.gz').exists())
            self.assertEqual(store.append(window(7))['new_records'], 2)

    def test_total_quota_includes_other_sessions(self):
        with tempfile.TemporaryDirectory() as name:
            first = IncrementalCrtArchive(name, 'native-42')
            first.append(window(5), 5)
            second = IncrementalCrtArchive(name, 'original-43', max_total_bytes=1)
            with self.assertRaisesRegex(ValueError, 'total archive quota'):
                second.append(window(5), 5)
            self.assertFalse(second.state_path.exists())
            self.assertEqual(len(list(first.records())), 3)

    def test_corrupt_archive_and_policy_change_are_rejected(self):
        with tempfile.TemporaryDirectory() as name:
            store = IncrementalCrtArchive(name, 'native-42')
            store.append(window(5), 5)
            changed = window(7)
            changed['input_control']['value'] = 0
            with self.assertRaisesRegex(ValueError, 'policy changed'):
                store.append(changed)
            (store.directory / '5-8.json.gz').write_bytes(b'corrupt')
            with self.assertRaisesRegex(ValueError, 'checksum differs'):
                list(store.records())


if __name__ == '__main__':
    unittest.main()
