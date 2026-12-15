"""Prevent a fixed-size or resized screenshot from proving widescreen execution."""
import argparse
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[3]/'tools/ui/rmlui'))
from native_capture import parse_size, read_rgba


class NativeCaptureTests(unittest.TestCase):
    def capture(self, root, width=2, height=3, client=None, pixels=None):
        path = root/'frame.rgba'
        client = client or (width, height)
        Path(str(path)+'.json').write_text(json.dumps(dict(width=width, height=height,
            client_width=client[0], client_height=client[1])), encoding='utf-8')
        path.write_bytes(bytes(24) if pixels is None else pixels)
        return path

    def test_exact_capture(self):
        with tempfile.TemporaryDirectory() as root:
            self.assertEqual(read_rgba(self.capture(Path(root)), (2, 3)), bytes(24))

    def test_same_byte_count_different_shape(self):
        with tempfile.TemporaryDirectory() as root:
            with self.assertRaisesRegex(ValueError, 'size mismatch'):
                read_rgba(self.capture(Path(root)), (3, 2))

    def test_renderer_and_client_must_agree(self):
        with tempfile.TemporaryDirectory() as root:
            with self.assertRaisesRegex(ValueError, 'size mismatch'):
                read_rgba(self.capture(Path(root), client=(4, 3)), (2, 3))

    def test_truncated_capture(self):
        with tempfile.TemporaryDirectory() as root:
            with self.assertRaisesRegex(ValueError, 'Truncated'):
                read_rgba(self.capture(Path(root), pixels=bytes(23)), (2, 3))

    def test_noninteger_metadata_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            with self.assertRaisesRegex(ValueError, 'Invalid'):
                read_rgba(self.capture(Path(root), width=2.0), (2, 3))

    def test_size_argument(self):
        self.assertEqual(parse_size('2560x1080'), (2560, 1080))
        for value in ('0x600', '800x0', '7681x1080', '800x600x4', 'wide'):
            with self.assertRaises(argparse.ArgumentTypeError):
                parse_size(value)


if __name__ == '__main__':
    unittest.main()
