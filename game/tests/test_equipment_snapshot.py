import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_inventory_snapshot import read_equipped


class EquipmentSnapshotTests(unittest.TestCase):
    def memory(self):
        data = bytearray(20000)
        struct.pack_into('<3I', data, 100+0x7c+12, 14000, 14004, 14004)
        struct.pack_into('<I', data, 14000, 15000)
        struct.pack_into('<I', data, 15000, 7) # Equip header is not its ID.
        struct.pack_into('<I', data, 15144, 3554)
        struct.pack_into('<I', data, 15400, 7)
        struct.pack_into('<I', data, 1000+2*2836+0x920, 7)
        return data

    def test_resolves_actual_sequence_not_item_id_and_preserves_empty_slots(self):
        data = self.memory()
        rows = read_equipped(lambda a,n: bytes(data[a:a+n]),100,1000)
        self.assertEqual(rows[2]['slots'][0],dict(id=3554,category=0,sequence=7))
        self.assertEqual(rows[0]['slots'],[None]*6)
        self.assertEqual(rows[2]['slots'][1:],[None]*5)

    def test_rejects_dangling_duplicate_and_unbounded_vectors(self):
        for failure in ['dangling','duplicate','unbounded']:
            data = self.memory()
            if failure=='dangling':
                struct.pack_into('<I',data,1000+2*2836+0x920,8)
            elif failure=='duplicate':
                struct.pack_into('<3I',data,100+0x7c+12,14000,14008,14008)
                struct.pack_into('<I',data,14004,15000)
            else:
                struct.pack_into('<3I',data,100+0x7c+12,14000,14000+40004,14000+40004)
            with self.subTest(failure=failure),self.assertRaises(ValueError):
                read_equipped(lambda a,n: bytes(data[a:a+n]),100,1000)

    def test_rejects_inventory_changed_during_read(self):
        data=self.memory()
        calls=0
        def read(address,size):
            nonlocal calls
            if address==100+0x7c:
                calls+=1
                if calls==2:data[address+4]^=1
            return bytes(data[address:address+size])
        with self.assertRaisesRegex(RuntimeError,'changed during observation'):
            read_equipped(read,100,1000)


if __name__=='__main__':
    unittest.main()
