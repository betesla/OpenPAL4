import json
import sys
import unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from pal4_reference_samples import FIELDS,project,encode,differences


class ReferenceSamplesTests(unittest.TestCase):
    def test_native_export_never_opens_original_document(self):
        d={k:1 for k in FIELDS}
        for k in ('position','direction','camera_eye','camera_target','camera_angles'):d[k]=[0,1,2]
        d.update(party={},scripts=dict(global_variables=[2],money=3),random_state=dict(index=1,state_words=[4]))
        check=dict(snapshot=dict(native_file='native.json'),inventory=dict(native=[]),equipped=dict(native=[]),actors=dict(native={}))
        with patch('pathlib.Path.read_text',return_value=json.dumps(d)) as read:
            a=project(check,'native')
        self.assertEqual(a['position'],[{'f32':'00000000'},{'f32':'0000803f'},{'f32':'00000040'}])
        self.assertEqual(a['money'],3)
        self.assertEqual(read.call_count,1)

    def test_single_bit_and_missing_field_are_reported(self):
        a=dict(vector=encode([1.0,-0.0]),id=3)
        b=dict(vector=encode([1.0,0.0]),id=3)
        self.assertEqual(differences(a,b)[0]['path'],'/vector/1/f32')
        self.assertTrue(differences(a,dict(vector=a['vector'])))

    def test_raw_process_pointer_cannot_enter_reference(self):
        with self.assertRaises(ValueError):encode(dict(actor_address=0x12345678))


if __name__=='__main__':unittest.main()
