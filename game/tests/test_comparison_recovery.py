import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_inventory_snapshot import read_items
from prepare_pal4_comparison_game import configure_window, prepare


class RecoveryTests(unittest.TestCase):
    def test_install_copies_required_settings_and_preserves_source(self):
        with tempfile.TemporaryDirectory(prefix='comparison-install-test-', dir='H:/PAL4/objs') as folder:
            root = Path(folder)
            source = root / 'source'
            source.mkdir()
            for name in ['PAL4.exe', 'CEGUIBase.dll', 'OIRAMLOOK.dll', 'Mss32.dll', 'PAL4.SET']:
                (source / name).write_bytes(b'fixture')
            config = b'width' + struct.pack('<i', 800) + b'height' + struct.pack('<i', 600)
            config += b'fullscreen' + struct.pack('<i', 0)
            (source / 'config.cfg').write_bytes(config)
            (source / 'gamedata').mkdir()
            (source / 'mss/win32').mkdir(parents=True)
            (source / 'mss/win32/mss32.dll').write_bytes(b'fixture')
            (source / 'mss/win32/mssmp3.asi').write_bytes(b'fixture-codec')
            (source / 'pal4_inject').mkdir()
            (source / 'pal4_inject/inject_settings.ini').write_text('borderless_window=1\ngamepad_enabled=1\n')
            checkpoint = root / '54.dat'
            checkpoint.write_bytes(struct.pack('<i', 2) + b'AA' + struct.pack('<13I', *([0] * 13)))
            cli = root / 'cli.exe'
            cli.write_bytes(b'fixture-cli')
            destination = root / 'comparison'
            prepare(source, destination, checkpoint, cli)
            self.assertEqual((destination / 'pal4.set').read_bytes(), b'fixture')
            self.assertEqual((source / 'config.cfg').read_bytes(), config)
            self.assertEqual((destination / 'save/0.dat').read_bytes(), checkpoint.read_bytes())
            self.assertEqual((destination / 'pal4_inject/inject_settings.ini').read_text(),
                             'borderless_window=0\ngamepad_enabled=0\n')
            archive = root / 'archive'
            (archive / 'save').mkdir(parents=True)
            (source / 'mss').rename(archive / 'mss')
            archived_checkpoint = archive / 'save/54.dat'
            archived_checkpoint.write_bytes(checkpoint.read_bytes())
            fallback = root / 'comparison-fallback'
            provenance = prepare(source, fallback, archived_checkpoint, cli)
            self.assertEqual(Path(provenance['miles_source']), archive / 'mss')
            (archive / 'mss/win32/mss32.dll').write_bytes(b'different-runtime')
            with self.assertRaisesRegex(ValueError, 'Miles runtime differs'):
                prepare(source, root / 'comparison-mismatch', archived_checkpoint, cli)
            self.assertFalse((root / 'comparison-mismatch').exists())

    def test_window_configuration_preserves_other_bytes(self):
        source = b'prefixwidth' + struct.pack('<i', 1920) + b'height' + struct.pack('<i', 1080)
        source += b'fullscreen' + struct.pack('<i', 1) + b'untouched-tail'
        result, previous = configure_window(source)
        self.assertEqual(previous, dict(width=1920, height=1080, fullscreen=1))
        self.assertEqual(result, b'prefixwidth' + struct.pack('<i', 800) + b'height' +
                         struct.pack('<i', 600) + b'fullscreen' + struct.pack('<i', 0) + b'untouched-tail')
        with self.assertRaises(ValueError):
            configure_window(source + b'width')

    def inventory(self):
        memory = bytearray(4096)
        struct.pack_into('<3I', memory, 112, 1000, 1024, 1024)
        struct.pack_into('<6I', memory, 1000, 2000, 3, 7, 2010, 8, 2)
        struct.pack_into('<I', memory, 2000, 3000)
        struct.pack_into('<I', memory, 2010, 3086)
        return memory

    def test_inventory_keeps_real_order_sequence_and_count(self):
        memory = self.inventory()
        rows = read_items(lambda a, n: bytes(memory[a:a+n]), 100)
        self.assertEqual(rows, [dict(id=3000, category=0, sequence=3, count=7),
                                dict(id=3086, category=0, sequence=8, count=2)])

    def test_inventory_rejects_corrupt_bounds(self):
        for end in [999, 1023, 1000 + 12 * 10001]:
            memory = self.inventory()
            struct.pack_into('<I', memory, 116, end)
            with self.assertRaises(ValueError):
                read_items(lambda a, n: bytes(memory[a:a+n]), 100)

    def test_inventory_rejects_count_changes_with_stable_header(self):
        memory = self.inventory()
        reads = 0
        def read(address, size):
            nonlocal reads
            if address == 1000:
                reads += 1
                if reads == 2:
                    struct.pack_into('<I', memory, 1008, 6)
            return bytes(memory[address:address+size])
        with self.assertRaises(RuntimeError):
            read_items(read, 100)


if __name__ == '__main__':
    unittest.main()
