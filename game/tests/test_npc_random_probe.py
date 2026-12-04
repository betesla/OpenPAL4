import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_npc_random_probe import read_random_helpers, tail_differences, random_helper_owners


class RandomHelperProbeTests(unittest.TestCase):
    def owner_fixture(self, base=0x10000):
        data=bytearray(0x2000)
        def write(offset,*values):struct.pack_into('<'+'I'*len(values),data,offset,*values)
        write(0x68c,base+0x1000,1)
        write(0x1000,base+0x1010)
        write(0x1010,base+0x1000,base+0x1000,base+0x1100)
        write(0x1100,0x842874)
        write(0x1138,base+0x688,base+0x6c8,base+0x1200)
        def read(address,size):
            result=bytes(data[address-base:address-base+size])
            self.assertEqual(len(result),size)
            return result
        actors=[dict(address=base,name='4036')]
        raw=dict(helpers=[dict(index=3,address=base+0x1200,vtable=0x842ae8,words=[0]*56)])
        return data,read,actors,raw

    def test_random_owner_uses_actual_task_and_actor_identity(self):
        _,read,actors,raw=self.owner_fixture()
        owners=random_helper_owners(read,actors,raw)
        _,other,relocated,other_raw=self.owner_fixture(0x20000)
        second=random_helper_owners(other,relocated,other_raw)
        self.assertEqual(owners[0]['npc'],second[0]['npc'])
        self.assertNotEqual(owners[0]['helper'],second[0]['helper'])
        self.assertEqual(owners[0]['index'],3)

    def test_random_owner_rejects_foreign_facet_and_unowned_helper(self):
        data,read,actors,raw=self.owner_fixture()
        struct.pack_into('<I',data,0x113c,0x206c8)
        with self.assertRaises(ValueError):random_helper_owners(read,actors,raw)
        _,read,actors,raw=self.owner_fixture()
        raw['helpers'][0]['address']+=4
        with self.assertRaises(ValueError):random_helper_owners(read,actors,raw)

    def test_random_owner_rejects_task_list_cycle(self):
        data,read,actors,raw=self.owner_fixture()
        struct.pack_into('<I',data,0x1010,0x11010)
        with self.assertRaises(RuntimeError):random_helper_owners(read,actors,raw)

    def fixture(self, base=0x10000):
        header = bytearray(38)
        struct.pack_into('<3I', header, 4, base + 256, base + 264, base + 264)
        words = [0] * 56
        words[0] = 0x842ae8
        words[47:56] = [0x40400000, 0x40000000, 0, 1, 2, 3, 4, 5, 6]
        blocks = {base + 56: bytes(header),
                  base + 256: struct.pack('<2I', base + 512, base + 1024),
                  base + 512: struct.pack('<I', 0x842898),
                  base + 1024: struct.pack('<56I', *words)}
        def read(address, size):
            data = blocks[address][:size]
            self.assertEqual(len(data), size)
            return data
        return blocks, read

    def test_relocation_does_not_mask_scalar_difference(self):
        _, read = self.fixture()
        raw, a = read_random_helpers(read, 0x10000)
        blocks, read_other = self.fixture(0x20000)
        other_raw, b = read_random_helpers(read_other, 0x20000)
        self.assertNotEqual(raw, other_raw)
        self.assertEqual(a, b)
        changed = bytearray(blocks[0x20400])
        struct.pack_into('<I', changed, 49 * 4, 0x80000000)
        blocks[0x20400] = changed
        _, b = read_random_helpers(read_other, 0x20000)
        self.assertEqual(tail_differences(a, b), [dict(
            index=1, field='elapsed', original=0, native=0x80000000)])

    def test_invalid_extent_and_duplicate_helpers_rejected(self):
        for extent in [(0x10100, 0x100fc, 0x10108), (0, 4, 4),
                       (0x10100, 0x10105, 0x10108),
                       (0x10100, 0x10108, 0x20100)]:
            blocks, read = self.fixture()
            header = bytearray(blocks[0x10038])
            struct.pack_into('<3I', header, 4, *extent)
            blocks[0x10038] = bytes(header)
            with self.subTest(extent=extent), self.assertRaises(ValueError):
                read_random_helpers(read, 0x10000)
        blocks, read = self.fixture()
        blocks[0x10100] = struct.pack('<2I', 0x10400, 0x10400)
        with self.assertRaises(ValueError):
            read_random_helpers(read, 0x10000)

    def test_unknown_type_and_changed_vector_fail_closed(self):
        blocks, read = self.fixture()
        blocks[0x10200] = struct.pack('<I', 0xdeadbeef)
        with self.assertRaises(ValueError):
            read_random_helpers(read, 0x10000)
        blocks, read = self.fixture()
        reads = 0
        def moving_read(address, size):
            nonlocal reads
            if address == 0x10100:
                reads += 1
                if reads == 2:
                    return struct.pack('<2I', 0x10400, 0x10200)
            return read(address, size)
        with self.assertRaises(RuntimeError):
            read_random_helpers(moving_read, 0x10000)


if __name__ == '__main__':
    unittest.main()
