"""Check sound archive generation and the Android offline resource list."""
import os
import sys
from pathlib import Path
import tempfile
import json
import zipfile
import unittest
from unittest.mock import patch

from package_sound import build_archive, portable_hash, source_files, verify_archive
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "game" / "ports" / "android"))
from package_offline_apk import CPKS, DATA_DIRS, resources, bundle


class SoundArchiveTests(unittest.TestCase):
    def test_casefold_and_hash_collision_guards(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'WA06.WAV').write_bytes(b'one')
            (root / 'other.mp3').write_bytes(b'two')
            self.assertEqual(portable_hash('WA06.WAV'), portable_hash('wa06.wav'))
            with patch('package_sound.portable_hash', return_value=123):
                with self.assertRaisesRegex(ValueError, 'hash collision'):
                    source_files(root)
            (root / 'nested').mkdir()
            with self.assertRaisesRegex(ValueError, 'Unexpected sound entry'):
                source_files(root)

    def test_offline_bundle_uses_one_sound_archive_and_keeps_ui(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder); data = root / 'gamedata'; data.mkdir()
            for name in CPKS: (data / name).write_bytes(b'CPK')
            for name in DATA_DIRS:
                (data / name).mkdir(); (data / name / 'sample').write_bytes(b'data')
            (data / 'PALSound').mkdir(); (data / 'PALSound' / 'WA06.wav').write_bytes(b'loose')
            sound = root / 'PALSound.cpk'; sound.write_bytes(b'archive')
            ui = root / 'ui'; ui.mkdir(); (ui / 'layouts').mkdir()
            members = {}
            import hashlib
            for name in ('layouts/MainWindow.rml','catalog.txt','sprites.txt'):
                content = name.encode(); (ui / name).write_bytes(content)
                members[name] = hashlib.sha256(content).hexdigest()
            (ui / 'deployment.json').write_text(json.dumps({'members': members}), encoding='utf-8')
            inputs = list(resources(data, ui, sound)); paths = [item[0] for item in inputs]
            self.assertEqual(paths.count('gamedata/PALSound.cpk'), 1)
            self.assertFalse(any(name.startswith('gamedata/PALSound/') for name in paths))
            self.assertIn('mods/openpal4/gamedatas/ui/layouts/MainWindow.rml', paths)
            base=root/'base.apk'; out=root/'output.apk'
            with zipfile.ZipFile(base, 'w') as z: z.writestr('AndroidManifest.xml', b'base')
            self.assertEqual(bundle(base, out, inputs), len(inputs))
            with zipfile.ZipFile(out) as z:
                self.assertIn('assets/pal4-offline/payload/gamedata/PALSound.cpk', z.namelist())
                self.assertNotIn('assets/pal4-offline/payload/gamedata/PALSound/WA06.wav', z.namelist())

    @unittest.skipUnless(os.environ.get('PAL4_CPK_TOOL'), 'set PAL4_CPK_TOOL to the existing CPK writer')
    def test_raw_roundtrip_and_corruption(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / 'sound'
            source.mkdir()
            (source / 'WA06.WAV').write_bytes(bytes(range(256)) * 13)
            (source / '40001.mp3').write_bytes(b'ID3\x00\xffsample')
            archive = root / 'PALSound.cpk'
            self.assertEqual(build_archive(source, archive, Path(os.environ['PAL4_CPK_TOOL'])), 2)
            self.assertEqual(verify_archive(archive, source_files(source)), 2)
            (source / 'WA06.WAV').write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'changed|differ'):
                verify_archive(archive, source_files(source))


if __name__ == '__main__':
    unittest.main()
