import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from prepare_rtvcat_game_memory import BINDINGS, retarget_object


def fixture(*names, defined=False):
    code = b'\x90\x90\xc3\xcc'
    symptr = 64
    symbols = bytearray()
    strings = bytearray(bytes(4))
    for name in names:
        offset = len(strings)
        strings.extend(name.encode('ascii') + b'\0')
        symbols.extend(struct.pack('<IIIhHBB', 0, offset, 0, 1 if defined else 0, 0, 2, 0))
    struct.pack_into('<I', strings, 0, len(strings))
    header = struct.pack('<HHIIIHH', 0x14c, 1, 0, symptr, len(names), 0, 0)
    section = struct.pack('<8sIIIIIIHHI', b'.text', 0, 0, len(code), 60, 0, 0, 0, 0, 0x60000020)
    return header + section + code + symbols + strings + b'debug payload stays at original offset\0'


class BindingTests(unittest.TestCase):
    def test_preserves_sections_debug_and_unrelated_symbols(self):
        raw = fixture(*BINDINGS, '_malloc')
        bound, changes = retarget_object(raw, BINDINGS)
        self.assertEqual(bound[12:len(raw)], raw[12:])
        self.assertEqual(bound[:8], raw[:8])
        pointer, = struct.unpack_from('<I', bound, 8)
        self.assertEqual(pointer, len(raw))
        self.assertEqual([c['from'] for c in changes], list(BINDINGS))
        count, = struct.unpack_from('<I', bound, 12)
        self.assertEqual(count, 3)
        for row in changes:
            zero, name = struct.unpack_from('<II', bound, pointer + row['symbol_index'] * 18)
            self.assertEqual(zero, 0)
            start = pointer + count * 18 + name
            self.assertEqual(bound[start:bound.index(b'\0', start)].decode(), row['to'])
        # The unrelated short external remains bit-identical at its new table.
        self.assertEqual(bound[pointer+36:pointer+54], raw[64+36:64+54])

    def test_rejects_defined_allocator_symbol(self):
        with self.assertRaisesRegex(ValueError, 'undefined external'):
            retarget_object(fixture(*BINDINGS, defined=True), BINDINGS)

    def test_rejects_missing_or_duplicate_import(self):
        for raw in (fixture('??2@YAPAXI@Z'), fixture(*BINDINGS, '??2@YAPAXI@Z')):
            with self.assertRaisesRegex(ValueError, 'inventory'):
                retarget_object(raw, BINDINGS)

    def test_rejects_bad_tables(self):
        for raw in (b'', fixture(*BINDINGS)[:63]):
            with self.assertRaises(ValueError):
                retarget_object(raw, BINDINGS)


if __name__ == '__main__':
    unittest.main()
