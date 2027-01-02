"""Check sound archive generation and the Android offline resource list."""
import hashlib
import sys
from pathlib import Path
import tempfile
import json
import zipfile
import unittest
from unittest.mock import patch

from package_sound import build_archive, portable_hash, source_files, verify_archive
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "game" / "ports" / "android"))
from package_offline_apk import resources, bundle
from pal4_data_package import AUDIO_CPK_SHA256, ORIGINAL_CPK_SHA256
from test_pal4_data_package import TEST_AUDIO, fixture_path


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

    def test_offline_bundle_uses_both_audio_archives_and_keeps_ui(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder); data = root / 'gamedata'; data.mkdir()
            cpks = {}
            for name in ORIGINAL_CPK_SHA256:
                path = fixture_path(root, name)
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b'CPK')
                cpks[name] = hashlib.sha256(b'CPK').hexdigest()
            for name in ('Common','cursor'):
                (data / name).mkdir(); (data / name / 'sample').write_bytes(b'data')
            (data / 'PALSound').mkdir(); (data / 'PALSound/ok.wav').write_bytes(b'PALSound')
            (data / 'Music').mkdir(); (data / 'Music/ok.smp').write_bytes(b'Music')
            ui = root / 'ui'; ui.mkdir(); (ui / 'layouts').mkdir()
            members = {}
            for name in ('layouts/MainWindow.rml','catalog.txt','sprites.txt'):
                content = name.encode(); (ui / name).write_bytes(content)
                members[name] = hashlib.sha256(content).hexdigest()
            (ui / 'deployment.json').write_text(json.dumps({'members': members}), encoding='utf-8')
            with patch.dict(ORIGINAL_CPK_SHA256,cpks), patch.dict(AUDIO_CPK_SHA256,TEST_AUDIO):
                inputs = list(resources(data, ui, root))
            paths = [item[0] for item in inputs]
            self.assertEqual(paths.count('gamedata/PALSound.cpk'), 1)
            self.assertEqual(paths.count('gamedata/Music.cpk'), 1)
            self.assertFalse(any(name.startswith(('gamedata/PALSound/','gamedata/Music/')) for name in paths))
            self.assertIn('mods/openpal4/gamedatas/ui/layouts/MainWindow.rml', paths)
            base=root/'base.apk'; out=root/'output.apk'
            with zipfile.ZipFile(base, 'w') as z: z.writestr('AndroidManifest.xml', b'base')
            self.assertEqual(bundle(base, out, inputs), len(inputs))
            with zipfile.ZipFile(out) as z:
                for audio in ('PALSound','Music'):
                    name = 'assets/pal4-offline/payload/gamedata/' + audio + '.cpk'
                    self.assertEqual(z.getinfo(name).compress_type, zipfile.ZIP_STORED)
                    self.assertEqual(hashlib.sha256(z.read(name)).hexdigest(), TEST_AUDIO['gamedata/'+audio.lower()+'.cpk'])
            (root / 'Music.cpk').write_bytes(b'tampered')
            with self.assertRaisesRegex(ValueError,'integrity'):
                bundle(base, root/'tampered.apk', inputs)

    def test_raw_roundtrip_and_corruption(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / 'sound'
            source.mkdir()
            (source / 'WA06.WAV').write_bytes(bytes(range(256)) * 13)
            (source / '40001.mp3').write_bytes(b'ID3\x00\xffsample')
            archive = root / 'PALSound.cpk'
            self.assertEqual(build_archive(source, archive), 2)
            self.assertEqual(verify_archive(archive, source_files(source)), 2)
            with self.assertRaises(FileExistsError):
                build_archive(source, archive)
            other = root / 'other'
            other.mkdir()
            for path in reversed(list(source.iterdir())):
                (other / path.name.lower()).write_bytes(path.read_bytes())
            second = root / 'another.cpk'
            build_archive(other,second)
            self.assertEqual(archive.read_bytes(), second.read_bytes())
            (source / 'WA06.WAV').write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'changed|differ'):
                verify_archive(archive, source_files(source))


if __name__ == '__main__':
    unittest.main()
