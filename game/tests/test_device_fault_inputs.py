import copy
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_device_fault_probe import validate_rows


class DeviceInputs(unittest.TestCase):
    def setUp(self):
        self.rows = [dict(pid=100, frame=frame, request=1000+frame, ordinal=i,
                          stage=stage, actual=0, supplied=status, applied=True)
                     for i, (frame, stage, status) in enumerate([
                         (6, 'cooperative', 0x88760868), (7, 'cooperative', 0x88760868),
                         (8, 'cooperative', 0x88760869), (16, 'presentation', 0x88760868),
                         (17, 'cooperative', 0x88760869)])]

    def test_complete_and_prefix(self):
        self.assertEqual(len(validate_rows(self.rows, 100, 24, (6, 2, 16))), 5)
        self.assertEqual(len(validate_rows(self.rows[:2], 100, 7, (6, 2, 16))), 2)

    def test_reject_wrong_receipt(self):
        for field, bad in [('pid', 101), ('frame', 5), ('ordinal', 1), ('stage', 'presentation'),
                           ('supplied', 0), ('actual', 0x88760868), ('applied', 1), ('request', True)]:
            rows = copy.deepcopy(self.rows); rows[0][field] = bad
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate_rows(rows, 100, 24, (6, 2, 16))

    def test_reject_missing_duplicate_or_early(self):
        for rows, frame in [(self.rows[:-1], 24), (self.rows+self.rows[:1], 24), (self.rows, 16)]:
            with self.assertRaises(ValueError): validate_rows(rows, 100, frame, (6, 2, 16))

    def test_grant_identity(self):
        requests = {row['frame']: row['request'] for row in self.rows}
        validate_rows(self.rows, 100, 24, (6, 2, 16), requests)
        requests[6] += 1
        with self.assertRaises(ValueError): validate_rows(self.rows, 100, 24, (6, 2, 16), requests)


if __name__ == '__main__': unittest.main()
