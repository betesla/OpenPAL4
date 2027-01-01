import hashlib
import struct
import zlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile
import pal4_data_package
from pal4_data_package import DIRS, UI_PREFIX, UI_REQUIRED, build, verify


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


def fixture_path(game, relative):
    if relative.count('/') == 1:
        return game / 'gamedata' / Path(relative).name.upper()
    return game / relative.replace('/palworld/', '/PALWorld/').replace('/combatworld/', '/CombatWorld/')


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
            (self.data / name / 'ok.bin').write_bytes(name.encode())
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
        (folder / '1.dat').write_bytes(b'duplicate')
        with self.assertRaisesRegex(ValueError, '编号重复'):
            pal4_data_package.build_saves(folder, self.base / 'duplicate.pal4save')
        (folder / '1.dat').unlink()
        (folder / '001.dat').write_bytes(b'')
        with self.assertRaisesRegex(ValueError, '文件大小'):
            pal4_data_package.build_saves(folder, self.base / 'empty.pal4save')

    def test_legacy_packed_sound_package_remains_extractable(self):
        build(self.game, self.pack)
        legacy = self.base / 'legacy.pal4data'
        with zipfile.ZipFile(self.pack) as old:
            entries = [(n, old.read(n)) for n in old.namelist()[1:]
                       if not n.casefold().startswith('gamedata/palsound/')]
        entries.append(('gamedata/PALSound.cpk', b'packed'))
        manifest = 'OPENPAL4-DATA-1\n' + ''.join(
            f'{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{name}\n'
            for name, data in entries)
        with zipfile.ZipFile(legacy, 'w', compression=zipfile.ZIP_STORED) as z:
            z.writestr('manifest.tsv', manifest)
            for name, data in entries:
                z.writestr(name, data)
        out = self.base / 'legacy-output'
        self.assertEqual(verify(legacy, out), (len(entries), 0))
        self.assertEqual((out / 'gamedata' / 'PALSound.cpk').read_bytes(), b'packed')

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
        for term in ('steam', '方块游戏', '修复'):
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
