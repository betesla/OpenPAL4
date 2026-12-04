import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_actor_shadow_probe import read_shadows


class ShadowReadbackTests(unittest.TestCase):
    def memory(self, party, raster, backend):
        blocks = {}
        for index in range(4):
            actor = party + index * 2836
            words = [0] * 22
            if index == 0:
                words[5], words[8], words[21] = 1, raster, 2
                words[15:21] = [0x3f800000] * 6
            blocks[actor + 44] = struct.pack('<I', 1 if index == 0 else 0)
            blocks[actor + 56] = struct.pack('<22I', *words)
        header = bytearray(52)
        struct.pack_into('<I', header, 0, raster)
        struct.pack_into('<3i', header, 12, 64, 64, 32)
        header[32] = 5
        blocks[raster] = bytes(header)
        blocks[raster + 64] = struct.pack('<I', backend) + bytes(32)

        def read(address, size):
            return blocks[address][:size]
        return blocks, read

    def test_owner_addresses_do_not_hide_resource_changes(self):
        blocks, read = self.memory(0x10000, 0x20000, 0x30000)
        raw, a = read_shadows(read, 0x10000, 64)
        _, other = self.memory(0x40000, 0x50000, 0x60000)
        raw_other, b = read_shadows(other, 0x40000, 64)
        self.assertNotEqual(raw, raw_other)
        self.assertEqual(a, b)
        header = bytearray(blocks[0x20000])
        struct.pack_into('<i', header, 12, 128)
        blocks[0x20000] = bytes(header)
        self.assertNotEqual(read_shadows(read, 0x10000, 64)[1], b)

    def test_null_backend_is_observed_not_filled_in(self):
        _, read = self.memory(0x10000, 0x20000, 0)
        raw, projected = read_shadows(read, 0x10000, 64)
        self.assertEqual(raw[0]['rasters'][0]['backend'], 0)
        self.assertFalse(projected[0]['rasters'][0]['backend_present'])
        self.assertFalse(projected[0]['rasters'][1]['present'])
        self.assertEqual(projected[1]['rasters'], [])

    def test_invalid_owner_or_plugin_offset_rejected(self):
        _, read = self.memory(0x10000, 0x20000, 0x30000)
        for party, offset in [(0, 64), (0xffffffff, 64), (0x10000, 0), (0x10000, 512)]:
            with self.subTest(party=party, offset=offset), self.assertRaises(ValueError):
                read_shadows(read, party, offset)


if __name__ == '__main__':
    unittest.main()
