import hashlib
import json
import struct
import zlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile
import pal4_data_package
from pal4_data_package import DIRS, UI_PREFIX, UI_REQUIRED, build, verify

# Fixed one-member archives, not hashes derived from the writer under test.
TEST_AUDIO = {
    'gamedata/music.cpk': 'be021a1ae699063e5fd5d80e73941eca4fb2f42b932d3d1975271b20fe2c1396',
    'gamedata/palsound.cpk': '81a3b829dd36877a4c0a07370ddc3c92d6184a43fff2a83c3ec36a49a5234091',
}


def layered_dat(*, base=None, corrupt_layer=False):
    # Independent wire vector; the layer is neither JSON nor UTF-8.
    def word(n):
        return struct.pack("<I", n)

    def blob(b):
        return word(len(b)) + b

    if base is None:
        base = blob(b"PAL4") + bytes(0x34)
    payload = b"\xff\x00\xfe" * 350000
    body = (b"P4LAY001" + b"".join(map(blob, [b"pal4.base", b"branch", b"current", b"old", b"lock",
            base, b"embedded-preview", b"runtime"])) + word(1) +
            blob(b"unknown.mod") + blob(b"author") + blob(b"chapter-1") + word(123) +
            word(1) + blob(b"dependency") + blob(payload) + word(zlib.crc32(payload) ^ int(corrupt_layer)))
    return body + word(zlib.crc32(body))


def save_zip(path, dat):
    members = {"save/001.dat": dat, "save/1.png": b"stale"}
    index = "OPENPAL4-SAVE-1\n" + "".join(
        f"{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{name}\n" for name, data in members.items())
    with zipfile.ZipFile(path, "x", compression=zipfile.ZIP_STORED) as archive:
        archive.writestr("manifest.tsv", index)
        for name, data in members.items():
            archive.writestr(name, data)


class StockManifest(unittest.TestCase):
    def test_original_manifest_has_85_canonical_sha256_entries(self):
        manifest = pal4_data_package.ORIGINAL_CPK_SHA256
        self.assertEqual([sum(n.count('/') == depth for n in manifest) for depth in (1, 2, 3)],
                         [12, 34, 39])
        for name, digest in manifest.items():
            self.assertRegex(name, r'^gamedata/(?:palworld/(?:combatworld/)?)?[a-z0-9]+\.cpk$')
            self.assertRegex(digest, r'^[0-9a-f]{64}$')
        self.assertEqual(pal4_data_package.AUDIO_CPK_SHA256.keys(), TEST_AUDIO.keys())
        self.assertTrue(manifest.keys().isdisjoint(TEST_AUDIO))


def fixture_path(game, relative):
    if relative.count('/') == 1:
        return game / 'gamedata' / Path(relative).name.upper()
    return game / relative.replace('/palworld/', '/PALWorld/').replace('/combatworld/', '/CombatWorld/')


class HdMakerFonts(unittest.TestCase):
    @patch('hd_ui.validate_font')
    def test_original_faces_on_clean_pc(self, validate):
        from hd_ui import resolve_fonts
        with tempfile.TemporaryDirectory() as temp, patch.dict('os.environ', {}, clear=True):
            game = Path(temp)
            original = game / 'export'
            original.mkdir()
            for face in ('kai.TTF', 'SystemBold.TTF'):
                (original / face).touch()
            fonts = resolve_fonts(game, game / 'absent', original)
            self.assertEqual(fonts['libian'], original / 'kai.TTF')
            self.assertEqual(fonts['simhei'], original / 'SystemBold.TTF')
            self.assertEqual(len(fonts), 4)

    @patch('hd_ui.validate_font')
    def test_resolve_fonts(self, check_font):
        from hd_ui import resolve_fonts
        with tempfile.TemporaryDirectory() as temp, patch.dict('os.environ', {}, clear=True):
            game = Path(temp)
            fonts = game / 'Fonts'
            fonts.mkdir()
            bundled = game / 'hd-fonts'
            for name in ('SIMLI.TTF', 'simhei.ttf', 'STXINGKA.TTF'):
                (fonts / name).touch()
            with self.assertRaisesRegex(FileNotFoundError, '方正隶变简体'):
                resolve_fonts(game, bundled)
            (fonts / 'FZLBJW.TTF').touch()
            self.assertEqual(resolve_fonts(game, bundled)['libian'], fonts / 'FZLBJW.TTF')
            bundled.mkdir()
            for name in ('libian', 'simhei', 'lisu', 'stxingkai'):
                (bundled / f'pal4-{name}.ttf').touch()
            found = resolve_fonts(game, bundled)
            self.assertEqual(len(found), 4)
            self.assertTrue(all(p.parent == bundled for p in found.values()))
            self.assertEqual([args.args[0] for args in check_font.call_args_list[-4:]], list(found.values()))

    def test_load_actual_fonts_and_reject_corrupt_optional_face(self):
        from hd_ui import resolve_fonts
        bundled = Path(__file__).resolve().parents[2] / 'hd-fonts'
        with tempfile.TemporaryDirectory() as temp, patch.dict('os.environ', {}, clear=True):
            game = Path(temp)
            self.assertEqual(len(resolve_fonts(game, bundled)), 4)
            for key in ('simhei', 'stxingkai'):
                with self.subTest(key=key):
                    broken = game / f'pal4-{key}.ttf'
                    broken.write_bytes(b'not a font' * 256)
                    with self.assertRaisesRegex(ValueError, broken.name):
                        resolve_fonts(bundled, game)
                    broken.unlink()


class PreparedHdUi(unittest.TestCase):
    page = 'skins/atlases/shared-0.tga'
    artwork = ('buttons/xindekaishi1.tga', 'skins/title-Sample01logo.tga',
               'skins/hd-sidebar-xianshu.tga', 'skins/hd-kuang0-xianshukuang1.tga')

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.ui = Path(temp.name)
        for name in UI_REQUIRED:
            self.put(name, b'fixture')

    def put(self, name, data):
        path = self.ui / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def receipt(self, **fields):
        fields['members'] = {p.relative_to(self.ui).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
                             for p in self.ui.rglob('*') if p.is_file() and p.name != 'deployment.json'}
        self.put('deployment.json', json.dumps(fields).encode())

    def adaptive(self):
        self.put('layouts/magicWindow.rml', b'<rml/>')
        self.put('manifest.json', json.dumps({'project_images': [{'file': n} for n in self.artwork]}).encode())
        self.put('sprites.txt', b'set:a image:b\tsprites/b.tga\n')
        header = struct.pack('<BBB9xHHBB', 0, 0, 2, 40, 8, 32, 8)
        return header + bytes(40 * 8 * 4)

    def atlases(self):
        self.put(self.page, self.adaptive())
        lines = [f'{name}\t{self.page}\t{i*8+2} 2 4 4\n'
                 for i, name in enumerate((*self.artwork, 'sprites/b.tga'))]
        self.put('atlases.txt', ''.join(lines).encode())
        self.receipt(atlas_format=1, packed_images=len(lines), atlas_pages=1)
        return lines

    def test_adaptive_loose_requires_all_art_and_sprites(self):
        tga = self.adaptive()
        for name in (*self.artwork, 'sprites/b.tga'):
            self.put(name, tga)
        self.receipt()
        self.assertEqual(pal4_data_package.validate_prepared_hd_ui(self.ui), self.ui)
        # Stale files from the old converter cannot bypass adaptive checks.
        self.put('skins/battle-text-hkab.tga', b'legacy')
        self.put('toolbar/juqing-frame-1.tga', b'legacy')
        for name in (self.artwork[0], 'sprites/b.tga'):
            with self.subTest(name=name):
                (self.ui / name).unlink()
                self.receipt()
                with self.assertRaisesRegex(ValueError, '缺少单图'):
                    pal4_data_package.validate_prepared_hd_ui(self.ui)
                self.put(name, tga[:-1])
                self.receipt()
                with self.assertRaisesRegex(ValueError, '不完整'):
                    pal4_data_package.validate_prepared_hd_ui(self.ui)
                self.put(name, tga)

    def test_atlas_cannot_fall_back_to_legacy_by_dropping_version(self):
        self.atlases()
        self.put('skins/battle-text-hkab.tga', b'legacy')
        self.put('toolbar/juqing-frame-1.tga', b'legacy')
        self.receipt()
        with self.assertRaisesRegex(ValueError, '版本声明'):
            pal4_data_package.validate_prepared_hd_ui(self.ui)

    def test_prepared_fonts_must_exist_and_load_even_with_matching_hashes(self):
        self.atlases()
        self.put('custom-fonts.txt', b'fonts/pal4-simhei.ttf\tpal4-simhei\r\n')
        self.receipt(atlas_format=1)
        with self.assertRaisesRegex(ValueError, '缺少文件'):
            pal4_data_package.validate_prepared_hd_ui(self.ui)
        self.put('fonts/pal4-simhei.ttf', b'bad font' * 256)
        self.receipt(atlas_format=1)
        with self.assertRaisesRegex(ValueError, '无法加载'):
            pal4_data_package.validate_prepared_hd_ui(self.ui)

    def test_legacy_still_requires_both_processed_images(self):
        for name in ('skins/battle-text-hkab.tga', 'toolbar/juqing-frame-1.tga'):
            self.put(name, b'legacy')
        self.receipt()
        self.assertEqual(pal4_data_package.validate_prepared_hd_ui(self.ui), self.ui)
        for name in ('skins/battle-text-hkab.tga', 'toolbar/juqing-frame-1.tga'):
            (self.ui / name).unlink()
            self.receipt()
            with self.assertRaises(ValueError):
                pal4_data_package.validate_prepared_hd_ui(self.ui)
            self.put(name, b'legacy')

    def test_atlas_and_mixed_deployments(self):
        lines = self.atlases()
        self.assertEqual(pal4_data_package.validate_prepared_hd_ui(self.ui), self.ui)
        self.put('sprites/b.tga', (self.ui / self.page).read_bytes())
        self.put('atlases.txt', ''.join(lines[:-1]).encode())
        self.receipt(atlas_format=1)
        self.assertEqual(pal4_data_package.validate_prepared_hd_ui(self.ui), self.ui)

    def test_all_members_authenticated(self):
        self.atlases()
        for name in ('atlases.txt', self.page, 'layouts/magicWindow.rml'):
            original = (self.ui / name).read_bytes()
            self.put(name, original + b' ')
            with self.assertRaisesRegex(ValueError, '文件校验失败'):
                pal4_data_package.validate_prepared_hd_ui(self.ui)
            self.put(name, original)
        self.put('skins/unlisted.tga', b'extra')
        with self.assertRaises(ValueError):
            pal4_data_package.validate_prepared_hd_ui(self.ui)

    def test_invalid_index_even_with_matching_hashes(self):
        lines = self.atlases()
        valid = ''.join(lines)
        for index in ('', ''.join(lines[1:]), ''.join(lines[:-1]), valid + lines[0],
                      valid.replace('2 2 4 4', '2 2 0 4', 1), valid.replace('2 2 4 4', '39 2 4 4', 1),
                      valid.replace(self.page, 'skins/atlases/missing-0.tga'),
                      valid.replace(self.page, 'skins/../' + self.page),
                      valid.replace('sprites/b.tga', 'sprites/other.tga')):
            with self.subTest(index=index):
                self.put('atlases.txt', index.encode())
                self.receipt(atlas_format=1)
                with self.assertRaises(ValueError):
                    pal4_data_package.validate_prepared_hd_ui(self.ui)

    def test_reject_wrong_version_and_truncated_atlas(self):
        self.atlases()
        for version in (True, 2, '1', None):
            self.receipt(atlas_format=version)
            with self.assertRaises(ValueError):
                pal4_data_package.validate_prepared_hd_ui(self.ui)
        self.receipt(atlas_format=1, packed_images=4)
        with self.assertRaises(ValueError):
            pal4_data_package.validate_prepared_hd_ui(self.ui)
        self.put(self.page, (self.ui / self.page).read_bytes()[:-1])
        self.receipt(atlas_format=1)
        with self.assertRaises(ValueError):
            pal4_data_package.validate_prepared_hd_ui(self.ui)

    def test_cannot_omit_representative_art_from_both_catalogs(self):
        lines = self.atlases()
        self.put('manifest.json', json.dumps({'project_images': [{'file': n} for n in self.artwork[:-1]]}).encode())
        self.put('atlases.txt', ''.join(lines[:3] + lines[4:]).encode())
        self.receipt(atlas_format=1)
        with self.assertRaises(ValueError):
            pal4_data_package.validate_prepared_hd_ui(self.ui)


class Smoke(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.base = Path(self.tmp.name)
        self.game = self.base / 'original'
        self.data = self.game / 'gamedata'
        self.data.mkdir(parents=True)
        for name in (*DIRS, 'PALSound'):
            (self.data / name).mkdir()
            leaf = {'Music': 'ok.smp', 'PALSound': 'ok.wav'}.get(name, 'ok.bin')
            (self.data / name / leaf).write_bytes(name.encode())
        audio = patch.dict(pal4_data_package.AUDIO_CPK_SHA256, TEST_AUDIO, clear=True)
        audio.start()
        self.addCleanup(audio.stop)
        # Keep the production path set intact, replacing only the hashes with
        # hashes of tiny fixtures. This exercises every required CPK path.
        fixture_hashes = {}
        for relative in pal4_data_package.ORIGINAL_CPK_SHA256:
            path = fixture_path(self.game, relative)
            path.parent.mkdir(parents=True, exist_ok=True)
            payload = relative.encode('utf-8')
            path.write_bytes(payload)
            fixture_hashes[relative] = hashlib.sha256(payload).hexdigest()
        self.hash_patch = patch.dict(pal4_data_package.ORIGINAL_CPK_SHA256, fixture_hashes, clear=True)
        self.hash_patch.start()
        self.addCleanup(self.hash_patch.stop)
        s = self.game / 'save'
        s.mkdir()
        (s / '0.DAT').write_bytes(b'an actual game save fixture')
        (s / '0.PNG').write_bytes(b'paired preview')
        (s / '1.PNG').write_bytes(b'unpaired preview')
        (s / 'password.txt').write_text('must not include')
        self.pack = self.base / 'test.pal4data'

    def test_unknown_layers_preserved_by_both_package_types(self):
        source = self.game / "save"
        dat = layered_dat()
        (source / "0.DAT").write_bytes(dat)
        package = self.base / "only.pal4save"
        self.assertEqual(pal4_data_package.build_saves(source, package), (1, 1))
        build(self.game, self.pack, True)
        for archive in (package, self.pack):
            with zipfile.ZipFile(archive) as reader:
                self.assertEqual(reader.read("save/0.dat"), dat)
                self.assertNotIn("save/0.png", reader.namelist())
            dest = self.base / archive.stem
            verify(archive, dest, include_saves=True)
            self.assertEqual((dest / "save/0.dat").read_bytes(), dat)
        self.assertEqual((source / "0.PNG").read_bytes(), b"paired preview")
        # A sender may still have emitted a cached image. Verify it but
        # don't install it alongside an authoritative embedded thumbnail.
        foreign = self.base / "foreign.pal4save"
        save_zip(foreign, dat)
        out = self.base / "received"
        verify(foreign, out)
        self.assertEqual((out / "save/001.dat").read_bytes(), dat)
        self.assertFalse((out / "save/1.png").exists())

    def test_resealed_bad_layers_never_publish(self):
        source = self.game / "save"
        package = self.base / "refused.pal4save"
        dest = self.base / "received"
        for i, bad in enumerate((b"P4LAY002", layered_dat()[:-1], layered_dat(base=b"bad"),
                                 layered_dat(corrupt_layer=True))):
            (source / "0.DAT").write_bytes(bad)
            with self.assertRaisesRegex(ValueError, "分层存档"):
                pal4_data_package.build_saves(source, package)
            self.assertFalse(package.exists())
            foreign = self.base / f"bad-{i}.pal4save"
            save_zip(foreign, bad)
            with self.assertRaisesRegex(ValueError, "分层存档"):
                verify(foreign, dest)
            self.assertFalse(dest.exists())
        self.assertFalse(list(self.base.glob(".openpal4-*")))

    def test_numeric_dat_collision_also_rejected_in_full_archive(self):
        (self.game / "save/0000.dat").write_bytes(layered_dat())
        with self.assertRaisesRegex(ValueError, "编号重复"):
            build(self.game, self.pack, True)
        self.assertFalse(self.pack.exists())

    def test_default_is_resource_only(self):
        count, saves = build(self.game, self.pack)
        self.assertEqual(saves, 0)
        self.assertEqual(verify(self.pack), (count, 0))
        with zipfile.ZipFile(self.pack) as z:
            self.assertEqual(z.namelist()[0], 'manifest.tsv')
            self.assertTrue(all(not n.startswith('save/') for n in z.namelist()))
            self.assertTrue(all(m.compress_type == zipfile.ZIP_STORED for m in z.infolist()))
            for folder in ('Music', 'PALSound'):
                name = 'gamedata/' + folder
                self.assertFalse(any(n.startswith(name + '/') for n in z.namelist()))
                self.assertEqual(hashlib.sha256(z.read(name+'.cpk')).hexdigest(), TEST_AUDIO[name.lower()+'.cpk'])
                self.assertTrue((self.data / folder).is_dir())
                self.assertFalse((self.data / (folder+'.cpk')).exists())

    def test_canonical_archives_can_be_repacked_but_not_modified(self):
        build(self.game, self.pack)
        extracted = self.base / 'extracted'
        verify(self.pack, extracted)
        # Old Android roots retain loose files and precreated empty directories.
        for family in ('Music', 'PALSound'):
            (extracted / 'gamedata' / family).mkdir(exist_ok=True)
        (extracted / 'gamedata/Music/untouched.smp').write_bytes(b'old')
        copy = self.base / 'copy.pal4data'
        build(extracted, copy)
        self.assertEqual((extracted / 'gamedata/Music/untouched.smp').read_bytes(), b'old')
        with zipfile.ZipFile(copy) as z:
            self.assertFalse(any(n.startswith(('gamedata/Music/', 'gamedata/PALSound/')) for n in z.namelist()))
        with zipfile.ZipFile(copy) as z:
            for key, expected in TEST_AUDIO.items():
                name = next(n for n in z.namelist() if n.casefold() == key)
                self.assertEqual(hashlib.sha256(z.read(name)).hexdigest(), expected)
        target = extracted / 'gamedata/Music.cpk'
        target.write_bytes(b'not the canonical archive')
        with self.assertRaisesRegex(ValueError, 'SHA-256.*Music.cpk'):
            build(extracted, self.base / 'tampered.pal4data')

    def test_audio_tamper_rejected_even_with_fresh_manifest(self):
        build(self.game, self.pack)
        with zipfile.ZipFile(self.pack) as z:
            entries = [(n, z.read(n)) for n in z.namelist()[1:]]
        self.write_legacy([(n, b'changed' if n == 'gamedata/Music.cpk' else b) for n,b in entries])
        with self.assertRaisesRegex(ValueError, 'SHA-256.*Music.cpk'):
            verify(self.base / 'legacy.pal4data')
        (self.data / 'Music/ok.smp').write_bytes(b'music')
        self.pack.unlink()
        self.assert_rejected('gamedata/Music.cpk', hash_failure=True)

    def test_cancel_during_audio_readback_removes_private_stage(self):
        def cancel(label, *_):
            if 'PALSound.cpk（2/2）' in label:
                raise InterruptedError('cancelled')
        with self.assertRaises(InterruptedError):
            build(self.game, self.pack, progress=cancel)
        self.assertFalse(self.pack.exists())
        self.assertEqual(list(self.base.glob('.openpal4-*')), [])

    def test_gamepatch_palsound_fallback_uses_the_same_archive(self):
        patch_dir = self.game / 'gamepatch/gamedata'
        patch_dir.mkdir(parents=True)
        (self.data/'PALSound').rename(patch_dir/'PALSound')
        count, _ = build(self.game, self.pack)
        self.assertEqual(verify(self.pack), (count, 0))

    def test_opt_in_and_local_extraction_requires_separate_opt_in(self):
        count, saves = build(self.game, self.pack, True)
        self.assertEqual(saves, 1)
        out = self.base / 'PAL4'
        self.assertEqual(verify(self.pack, out), (count, 1))
        self.assertFalse((out / 'save').exists())
        with self.assertRaises(FileExistsError):
            verify(self.pack, out)
        out = self.base / 'PAL4-2'
        verify(self.pack, out, True)
        self.assertEqual((out / 'save' / '0.dat').read_bytes(), (self.game / 'save' / '0.DAT').read_bytes())
        self.assertEqual({p.name for p in (out / 'save').iterdir()}, {'0.dat', '0.png'})

    def test_explicit_custom_save_directory(self):
        custom = self.base / 'portable-save'
        custom.mkdir()
        (custom / '5.dat').write_bytes(b'custom')
        build(self.game, self.pack, True, custom)
        with zipfile.ZipFile(self.pack) as z:
            self.assertEqual(z.read('save/5.dat'), b'custom')
            self.assertNotIn('save/0.dat', z.namelist())

    def test_save_only_from_game_root_without_resources_and_extract(self):
        import shutil
        shutil.rmtree(self.data)
        package = self.base / 'only.pal4save'
        self.assertEqual(pal4_data_package.build_saves(self.game, package), (2, 1))
        with zipfile.ZipFile(package) as z:
            self.assertEqual(z.namelist(), ['manifest.tsv', 'save/0.dat', 'save/0.png'])
            self.assertTrue(z.read('manifest.tsv').startswith(b'OPENPAL4-SAVE-1\n'))
            self.assertTrue(all(m.compress_type == zipfile.ZIP_STORED for m in z.infolist()))
        out = self.base / 'save-extract'
        self.assertEqual(verify(package, out), (2, 1))
        self.assertEqual((out / 'save/0.dat').read_bytes(), b'an actual game save fixture')

    def test_save_only_numeric_slot_pairing_and_duplicate_rejection(self):
        folder = self.base / 'custom'
        folder.mkdir()
        (folder / '001.dat').write_bytes(b'save')
        (folder / '1.png').write_bytes(b'preview')
        output = self.base / 'custom.pal4save'
        self.assertEqual(pal4_data_package.build_saves(folder, output), (2, 1))
        self.assertEqual(verify(output), (2, 1))
        with zipfile.ZipFile(output) as z:
            self.assertEqual(z.namelist(), ['manifest.tsv', 'save/1.dat', 'save/1.png'])
        (folder / '1.dat').write_bytes(b'duplicate')
        with self.assertRaisesRegex(ValueError, '编号重复'):
            pal4_data_package.build_saves(folder, self.base / 'duplicate.pal4save')
        (folder / '1.dat').unlink()
        (folder / '001.dat').write_bytes(b'')
        with self.assertRaisesRegex(ValueError, '文件大小'):
            pal4_data_package.build_saves(folder, self.base / 'empty.pal4save')

    def test_full_package_pairs_numeric_slots_and_writes_canonical_names(self):
        folder = self.game / 'save'
        (folder / '0001.DAT').write_bytes(b'one')
        (folder / '01.BMP').write_bytes(b'bitmap')
        (folder / '009.png').write_bytes(b'unpaired')
        count, saves = build(self.game, self.pack, True)
        self.assertEqual(saves, 2)
        self.assertEqual(verify(self.pack), (count, saves))
        with zipfile.ZipFile(self.pack) as z:
            self.assertEqual([n for n in z.namelist() if n.startswith('save/')],
                             ['save/0.dat', 'save/0.png', 'save/1.bmp', 'save/1.dat', 'save/1.png'])
            self.assertEqual(z.read('save/1.dat'), b'one')
            self.assertEqual(z.read('save/1.png'), b'unpaired preview')
        self.assertTrue((folder / '0001.DAT').exists())

    def test_full_package_rejects_ambiguous_slots_and_empty_saves(self):
        folder = self.game / 'save'
        for filename in ('00.dat', '000.png'):
            with self.subTest(filename=filename):
                alias = folder / filename
                alias.write_bytes(b'duplicate')
                with self.assertRaisesRegex(ValueError, '编号重复'):
                    build(self.game, self.pack, True)
                self.assertFalse(self.pack.exists())
                alias.unlink()
        (folder / '0002.dat').write_bytes(b'')
        with self.assertRaisesRegex(ValueError, '文件大小'):
            build(self.game, self.pack, True)
        self.assertFalse(self.pack.exists())

    def test_full_package_validation_accepts_legacy_padding_but_not_duplicate_aliases(self):
        names = [n for n, _, _ in pal4_data_package.source_files(self.game)]
        names.extend(['save/0002.dat', 'save/2.png'])
        pal4_data_package.validate_names(names)
        for alias in ('save/02.dat', 'save/002.png'):
            with self.subTest(alias=alias), self.assertRaisesRegex(ValueError, '编号重复'):
                pal4_data_package.validate_names(names + [alias])

    def test_legacy_packed_sound_package_remains_extractable(self):
        entries = [(n, p.read_bytes()) for n,p,_ in pal4_data_package.source_files(self.game)
                   if not n.casefold().startswith('gamedata/palsound/')]
        entries.append(('gamedata/PALSound.cpk', b'packed'))
        legacy = self.write_legacy(entries)
        out = self.base / 'legacy-output'
        self.assertEqual(verify(legacy, out), (len(entries), 0))
        self.assertEqual((out / 'gamedata' / 'PALSound.cpk').read_bytes(), b'packed')

    def test_loose_audio_still_extracts_and_mixed_duplicates_are_rejected(self):
        entries = [(n, p.read_bytes()) for n,p,_ in pal4_data_package.source_files(self.game)]
        out = self.base / 'legacy-output'
        self.assertEqual(verify(self.write_legacy(entries), out), (len(entries), 0))
        self.assertEqual((out / 'gamedata/Music/ok.smp').read_bytes(), b'Music')
        self.assertEqual((out / 'gamedata/PALSound/ok.wav').read_bytes(), b'PALSound')
        for key in ('Music','PALSound'):
            with self.assertRaisesRegex(ValueError, key):
                verify(self.write_legacy(entries + [('gamedata/'+key+'.cpk',b'duplicate')]))

    def write_legacy(self, entries):
        legacy = self.base / 'legacy.pal4data'
        manifest = 'OPENPAL4-DATA-1\n' + ''.join(
            f'{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{name}\n'
            for name, data in entries)
        with zipfile.ZipFile(legacy, 'w', compression=zipfile.ZIP_STORED) as z:
            z.writestr('manifest.tsv', manifest)
            for name, data in entries:
                z.writestr(name, data)
        return legacy

    def test_corrupt_payload_hash_and_no_leftover(self):
        build(self.game, self.pack)
        corrupt = self.base / 'corrupt.pal4data'
        with zipfile.ZipFile(self.pack) as old, zipfile.ZipFile(corrupt, 'w') as new:
            for n in old.namelist():
                b = old.read(n)
                new.writestr(n, b'0' * len(b) if n == 'gamedata/ui.cpk' else b)
        out = self.base / 'output'
        with self.assertRaisesRegex(ValueError, 'SHA-256'):
            verify(corrupt, out)
        self.assertFalse(out.exists())
        self.assertEqual(list(self.base.glob('.openpal4-*')), [])

    def test_missing_resource_output_untouched(self):
        (self.data / 'UI.CPK').unlink()
        self.assert_rejected('gamedata/ui.cpk')

    def assert_rejected(self, relative, *, hash_failure=False):
        with self.assertRaises(ValueError) as caught:
            build(self.game, self.pack)
        message = str(caught.exception).casefold().replace('\\', '/')
        self.assertIn(relative.casefold(), message)
        for term in ('steam', 'wegame', '方块游戏', '修复'):
            self.assertIn(term, message)
        if hash_failure:
            self.assertIn('sha-256', message)
        self.assertFalse(self.pack.exists())
        self.assertEqual(list(self.base.glob('.openpal4-*')), [])

    def test_missing_nested_cpk_is_rejected(self):
        relative = next(n for n in pal4_data_package.ORIGINAL_CPK_SHA256
                        if n.count('/') > 1)
        fixture_path(self.game, relative).unlink()
        self.assert_rejected(relative)

    def test_extra_cpk_is_rejected(self):
        for relative in ('gamedata/extra.cpk', 'gamedata/palsound.cpk',
                         'gamedata/palworld/extra.cpk', 'gamedata/mods/extra.CPK'):
            with self.subTest(relative=relative):
                path = fixture_path(self.game, relative)
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b'extra')
                try:
                    self.assert_rejected(relative)
                finally:
                    path.unlink()

    def test_same_size_tampering_is_rejected(self):
        paths = pal4_data_package.ORIGINAL_CPK_SHA256
        for relative in (next(n for n in paths if n.count('/') == depth) for depth in (1, 2, 3)):
            with self.subTest(relative=relative):
                path = fixture_path(self.game, relative)
                original = path.read_bytes()
                path.write_bytes(bytes([original[0] ^ 1]) + original[1:])
                try:
                    self.assert_rejected(relative, hash_failure=True)
                finally:
                    path.write_bytes(original)

    def test_cpk_changed_after_first_pass_cannot_be_published(self):
        target = self.data / 'UI.CPK'
        changed = False

        def mutate(label, done, total):
            nonlocal changed
            if not changed and done > total // 2:
                target.write_bytes(b'x' * target.stat().st_size)
                changed = True

        with self.assertRaisesRegex(ValueError, 'SHA-256.*ui.cpk'):
            build(self.game, self.pack, progress=mutate)
        self.assertFalse(self.pack.exists())
        self.assertEqual(list(self.base.glob('.openpal4-*')), [])

    def test_no_overwrite_existing_archive(self):
        self.pack.write_bytes(b'prior')
        with self.assertRaises(FileExistsError):
            build(self.game, self.pack)
        self.assertEqual(self.pack.read_bytes(), b'prior')

    def test_generated_ui_is_optional_but_must_be_complete_if_present(self):
        ui = self.base / 'deployed-ui'
        ui.mkdir()
        (ui / 'sprites.txt').write_text('incomplete')
        with self.assertRaisesRegex(ValueError, 'MainWindow'):
            build(self.game, self.pack, ui_dir=ui)
        for member in UI_REQUIRED:
            file = ui / member
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(member.encode())
        count, saves = build(self.game, self.pack, ui_dir=ui)
        with zipfile.ZipFile(self.pack) as z:
            self.assertEqual(z.read(UI_PREFIX+'layouts/MainWindow.rml'), b'layouts/MainWindow.rml')
        self.assertEqual(verify(self.pack), (count, 0))

    def test_reject_traversal_zip(self):
        zpath = self.base / 'bad.pal4data'
        name = 'gamedata/PALWorld/../../save/0.dat'
        payload = b'a'
        with zipfile.ZipFile(zpath, 'w') as z:
            z.writestr('manifest.tsv', f'OPENPAL4-DATA-1\n1\t{hashlib.sha256(payload).hexdigest()}\t{name}\n')
            z.writestr(name, payload)
        with self.assertRaises(ValueError):
            verify(zpath)


if __name__ == '__main__':
    unittest.main()
