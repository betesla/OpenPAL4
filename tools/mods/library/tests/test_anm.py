"""A track must have its own predecessor cycle even at the first sample."""
from pathlib import Path
import math
import struct
import sys
from unittest import TestCase, main

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from converters.anm import dense_cycles


def fixture():
    records = [
        struct.pack("<8fi", i // 3 * .5, 0, 0, 0, 1, i % 3, i, -i, max(i - 3, 0) * 36)
        for i in range(9)
    ]
    return struct.pack("<7If", 0x1B, 20 + 36*9, 0, 256, 1, 9, 0, 1.) + b"".join(records)


class DenseCycles(TestCase):
    def test_only_initial_link_words_change(self):
        source = fixture()
        revised = dense_cycles(source)
        self.assertEqual(revised, dense_cycles(revised))
        self.assertEqual(source[:32], revised[:32])
        self.assertEqual(source[32 + 108:], revised[32 + 108:])
        tracks = []
        for i in range(9):
            at = 32 + 36 * i
            self.assertEqual(source[at:at+32], revised[at:at+32])
            previous, = struct.unpack_from("<i", revised, at+32)
            self.assertEqual(previous, (i - 3) % 9 * 36)
            tracks.append(tracks[previous // 36] if 0 <= previous // 36 < i else len(tracks))
        self.assertEqual(tracks, [0, 1, 2] * 3)

    def test_do_not_guess_skeleton_or_patch_broken_data(self):
        for offset, fmt, value in [(0,"I",0x10), (20,"I",8), (28,"f",math.nan),
                                   (32+36,"f",.01), (32+36*4,"f",.51), (32+36*3+4,"f",.5),
                                   (32+36*7+20,"f",math.inf), (64,"i",216), (64+36*5,"i",36)]:
            with self.subTest(where=offset), self.assertRaises(ValueError):
                payload = bytearray(fixture())
                struct.pack_into("<"+fmt, payload, offset, value)
                dense_cycles(payload)
        with self.assertRaises(ValueError):
            dense_cycles(fixture()[:-1])


if __name__ == "__main__":
    main()
