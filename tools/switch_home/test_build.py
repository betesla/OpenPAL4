"""Offline input checks; no private dependencies, Nintendo content or builds."""
import struct
import unittest

import build


def player():
    data = bytearray(128)
    data[16:20] = b'NRO0'
    struct.pack_into('<I', data, 24, 128)
    struct.pack_into('<II', data, 32, 0, 128)
    nacp = bytearray(0x4000)
    nacp[:12] = b'PAL4 Vulkan\0'
    nacp[512:521] = b'OpenPAL4\0'
    nacp[0x3035] = 2
    nacp[0x3060:0x3066] = b'0.1.6\0'
    romfs = b' '.join(name+b'.spv' for name in (
        b'atomic_basic.vert', b'atomic_basic.frag', b'combat_oldtv.frag',
        b'scene_invert.frag', b'scene_blur.frag'))
    data += struct.pack('<4sI6Q', b'ASET', 0, 0, 0, 56, len(nacp), 56+len(nacp), len(romfs))
    return data + nacp + romfs


class HomeTest(unittest.TestCase):
    def test_release_identity(self):
        build.validate_player(player(), '0.1.6')
        with self.assertRaises(ValueError):
            build.validate_player(player(), '0.1.5')
        for offset in (16, 32, 128, 128+56, 128+56+512, 128+56+0x3035, -1):
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                data = player()
                data[offset] ^= 1
                build.validate_player(data, '0.1.6')

    def test_patch_retains_handoff(self):
        code = ('static char g_innerheap[0x4000];\n#define DEFAULT_NRO "sdmc:/hbmenu.nro"\nvoid loadNro(void)\n{\n'
                "    if (g_nextNroPath[0] == '\\0')\n    {\n"
                '        memcpy(g_nextNroPath, DEFAULT_NRO, sizeof(DEFAULT_NRO));\n    }\n'
                '    int fd = open(g_nextNroPath, O_RDONLY);\n}\n')
        patched = build.patch_loader(code)
        self.assertIn('DEFAULT_NRO PAL4_PLAYER', patched)
        self.assertIn("if (g_nextNroPath[0] == '\\0')\n    {\n"
                      "        if (player_started) exit_to_home();", patched)
        self.assertLess(patched.index('bootstrap_player()'), patched.index('open(g_nextNroPath'))
        for wrong in [code+code, patched, code.replace('O_RDONLY', 'O_RDWR')]:
            with self.assertRaises(ValueError):
                build.patch_loader(wrong)

    def test_player_path_matches_release(self):
        install = (build.HERE/'install.h').read_text(encoding='utf8')
        parent, _, name = build.release.INSTALL.rpartition('/')
        self.assertIn(f'#define PAL4_DIR "sdmc:/{parent}"', install)
        self.assertIn(f'#define PAL4_PLAYER PAL4_DIR "/{name}"', install)


if __name__ == '__main__':
    unittest.main()
