"""Offline sound bank transport: opaque test bytes only, no third-party assets."""
import hashlib
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest import TestCase, main
from unittest.mock import patch

HERE = Path(__file__).resolve()
sys.path[:0] = [str(HERE.parents[1]), str(HERE.parents[2])]
import build
from converters.sound_bank import bank, source


class SoundBankTest(TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)

    def convert(self, members, mp3=0, wav=1):
        return bank(members, self.root / "src", self.root / "store", expected={"mp3": mp3, "wav": wav})

    def test_exact_chunk_order_and_duplicate_storage(self):
        block = bytes(4 << 20)
        data = block + b"tail"
        entries = self.convert([("palsound/line.wav", data), ("palsound/2.mp3", block)], mp3=1)
        self.assertEqual(len(list((self.root / "store").iterdir())), 2)
        path = self.root / "src" / entries["stream/palsound/line.wav"]
        info = json.loads(path.read_bytes())
        self.assertEqual(info["size"], len(data))
        self.assertEqual(info["chunks"], [hashlib.sha256(part).hexdigest() for part in (block, b"tail")])

    def test_reject_invalid_and_partial_content(self):
        for key in ["../line.wav", "palsound/a/1.wav", "palsound/other.dll", "palsound/../x.wav"]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.convert([(key, b"x")])
        with self.assertRaises(ValueError):
            self.convert([])
        with self.assertRaises(ValueError):
            self.convert([("palsound/line.wav", b"x")] * 2, wav=2)
        with self.assertRaisesRegex(ValueError, "signed update"):
            list(source(self.root / "not-available.zip", dict(unverified=True)))

    def test_archive_budgets_include_names_and_signature(self):
        with patch.object(build, "sign", return_value=bytes(64)) as signer:
            files = {f"content/{i}": b"x" for i in range(8192)}
            accepted = build.archive(files, None)
            self.assertEqual(int.from_bytes(accepted[8:12], "little"), len(files))
            with self.assertRaises(ValueError):
                build.archive(dict(files, extra=b"x"), None)
            with patch.object(build, "MAX_ARCHIVE_BYTES", len(accepted) - 1):
                with self.assertRaises(ValueError):
                    build.archive(files, None)
            signer.assert_called_once()


if __name__ == "__main__":
    main()
