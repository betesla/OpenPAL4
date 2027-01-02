import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import pal4_game_detection as detection


class DetectionTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def write(self, path, content):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")

    def steam(self, library, folder="PAL4", appid="681820"):
        apps = library / "steamapps"
        self.write(apps / "appmanifest_681820.acf", f'"AppState" {{ "appid" "{appid}" "installdir" "{folder}" }}')
        game = apps / "common" / folder
        (game / "gamedata").mkdir(parents=True, exist_ok=True)
        return game.resolve()

    def test_steam_libraries_and_deduplication(self):
        client, other = self.root / "client", self.root / "other"
        first, second = self.steam(client), self.steam(other)
        escaped = str(other).replace("\\", "\\\\")
        self.write(client / "steamapps" / "libraryfolders.vdf", f'"libraryfolders" {{ "0" {{ "path" "{escaped}" }} "1" "{escaped}" }}')
        games = detection._detect_from_roots([client, client], [], [first])
        self.assertEqual(games, [("Steam", first), ("Steam", second)])

    def test_cube_wegame_and_invalid_metadata(self):
        client = self.root / "cube"
        apps = client / "games" / "apps"
        game = apps / "1000001"
        (game / "gamedata").mkdir(parents=True)
        self.write(apps / "app_1000001.manifest", json.dumps({"appid": "1000001"}))
        wegame = self.root / "wegame"
        (wegame / "gamedata").mkdir(parents=True)
        self.assertEqual(detection._detect_from_roots([], [client], [wegame, wegame]),
                         [("方块游戏", game.resolve()), ("WeGame", wegame.resolve())])
        self.write(apps / "app_1000001.manifest", '{broken')
        self.assertEqual(detection._detect_from_roots([], [client], []), [])

    def test_bad_steam_manifest_and_missing_gamedata(self):
        client = self.root / "steam"
        game = self.steam(client, appid="wrong")
        self.assertEqual(detection._detect_from_roots([client], [], []), [])
        self.write(client / "steamapps" / "appmanifest_681820.acf", '"appid" "681820" "installdir" "../escape"')
        self.assertEqual(detection._detect_from_roots([client], [], [self.root / "missing"]), [])
        self.assertTrue(game.exists())

    def test_no_winreg(self):
        with patch.object(detection, "winreg", None):
            self.assertEqual(detection.detect_games(), [])

    def test_registry_hives_views_and_values(self):
        class FakeRegistry:
            HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE = 1, 2
            KEY_WOW64_32KEY, KEY_WOW64_64KEY, KEY_READ = 4, 8, 16
            REG_SZ, REG_EXPAND_SZ = 1, 2
            calls = []
            class Key:
                def __init__(self, path): self.path = path
                def __enter__(self): return self
                def __exit__(self, *args): pass
            @classmethod
            def OpenKey(cls, parent, name, reserved=0, access=0):
                if isinstance(parent, int):
                    cls.calls.append((parent, access))
                    return cls.Key(name)
                return cls.Key(name)
            @staticmethod
            def EnumKey(key, index):
                if index == 0: return "仙剑奇侠传四 配音版"
                if index == 1: return "方块游戏平台"
                raise OSError()
            def QueryValueEx(self, key, name):
                if key.path == r"Software\Valve\Steam" and name == "SteamPath":
                    return str(self.client), self.REG_SZ
                if key.path == "方块游戏平台" and name == "InstallLocation":
                    return str(self.cube), self.REG_SZ
                if key.path == "仙剑奇侠传四 配音版" and name in ("InstallSource", "InstallLocation"):
                    return str(self.wegame), self.REG_SZ
                raise OSError()
        registry = FakeRegistry()
        registry.client, registry.cube, registry.wegame = self.root / "client", self.root / "cube", self.root / "wegame"
        with patch.object(detection, "winreg", registry):
            steam, cube, wegame = detection._registry_roots()
        self.assertEqual((steam, cube, wegame), ([registry.client], [registry.cube], [registry.wegame]))
        self.assertEqual(set(registry.calls), {(h, v | registry.KEY_READ) for h in (1, 2) for v in (4, 8)})


if __name__ == "__main__":
    unittest.main()
