"""Exercise the generator with a different real layout, not a second golden file."""
import copy
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ui"))
import generate


class Layout(unittest.TestCase):
    def setUp(self):
        self.spec = json.loads(generate.SPEC.read_text(encoding="utf8"))

    def bindings(self, spec):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "home.json"
            source.write_text(json.dumps(spec), encoding="utf8")
            return generate.generate(source)

    def reordered(self):
        rows = self.spec["layout"]["rows"]
        rows[2]["slots"].reverse()
        rows[2], rows[3] = rows[3], rows[2]
        rows[-1]["slots"] = ["exit", "help", "about"]
        self.spec["layout"]["margin"] = 80
        self.spec["layout"]["stackWidth"] = 610
        self.spec["versionLines"][0] = "Runtime: {core}"
        self.spec["settings"] = "Layout probe"
        self.spec["dataMenu"].reverse()
        self.spec["colors"]["dark"]["primary"] = "123abc"
        return self.bindings(self.spec)

    def test_reflow_updates_every_binding(self):
        files = self.reordered()
        namespace = {}
        exec(files[generate.LINUX], namespace)
        expected = ["data", "settings", "play", "exit", "help", "about"]
        items = namespace["HOME_ITEMS"]
        self.assertEqual([i.action for i in items], expected)
        self.assertEqual(items[0].box, (80, 147, 1120, 112))
        self.assertEqual(items[1].title, "Layout probe")
        self.assertEqual(namespace["DATA_CHOICES"][0], (True, self.spec["importSaves"]))
        self.assertIn("{true, importSaves, importSavesHint}", files[generate.NATIVE])
        self.assertIn('new DataChoice(true, "仅存档")', files[generate.ANDROID])
        self.assertEqual(namespace["home_versions"]("9", "Linux", "3"), ("Runtime: 9", "Linux  3"))
        native = files[generate.NATIVE].split("homeItems{{", 1)[1].split("}};", 1)[0]
        java = files[generate.ANDROID].split("HomeRow[] HOME_ROWS", 1)[1]
        for source, names in [(native, ["HomeAction::" + a.capitalize() for a in expected]),
                              (java, ["Slot." + a.upper() for a in expected])]:
            indices = [source.index(name) for name in names]
            self.assertEqual(indices, sorted(indices))
        self.assertIn("{80, 147, 1120, 112}", native)
        for source in files.values():
            for token in ("Layout probe", "123abc", "Runtime: "):
                self.assertIn(token, source)

    @unittest.skipUnless(shutil.which("javac") and shutil.which("java"), "requires JDK")
    def test_android_reordered_model(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "LauncherUi.java").write_text(self.reordered()[generate.ANDROID], encoding="utf8")
            (root / "Probe.java").write_text(r'''package org.pal4.port;
import static org.pal4.port.LauncherUi.*;
class Probe {
    public static void main(String[] args) {
        assert homeArrangement(590) == 1 && homeInset(1) == 18;
        assert HOME_ROWS[3].slots[0] == Slot.DATA;
        assert HOME_ROWS[4].slots[0] == Slot.SETTINGS;
        assert HOME_ROWS[7].slots[0] == Slot.EXIT;
        assert homeItem(Slot.SETTINGS).title.equals("Layout probe");
        assert DATA_CHOICES[0].saves && !DATA_CHOICES[1].saves;
        assert homeVersions("1", "Android", "2").equals("Runtime: 1\nAndroid  2");
    }
}''', encoding="utf8")
            subprocess.run(["javac", "-encoding", "UTF-8", "-d", ".", "LauncherUi.java", "Probe.java"],
                           cwd=root, check=True)
            subprocess.run(["java", "-ea", "-cp", ".", "org.pal4.port.Probe"], cwd=root, check=True)

    @unittest.skipUnless(sys.platform.startswith("linux") and shutil.which("c++"), "requires Linux C++20")
    def test_native_reordered_model(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            ui = root / "launcher/ui"
            ui.mkdir(parents=True)
            (ui / "home.h").write_text(self.reordered()[generate.NATIVE], encoding="utf8")
            for header in ("home_navigation.h", "adaptive_home.h"):
                shutil.copyfile(ROOT / "ui" / header, ui / header)
            (root / "probe.cpp").write_text('''#include "launcher/ports/switch/launcher_tap.h"
#include "launcher/ports/apple/launcher_navigation.h"
#include "launcher/ui/adaptive_home.h"
using namespace pal4::switch_game;
namespace apple = pal4::apple::navigation;
static_assert(LauncherTap({81, 148}, Page::home, false, false).item == Item::data);
static_assert(LauncherTap({81, 290}, Page::home, false, false).item == Item::settings);
static_assert(LauncherTap({80, 218}, Page::manage, false, false).item == Item::manageSaves);
static_assert(Move(Item::settings, 0, -1, {}) == Item::data);
static_assert(Move(Item::about, 1, 0, {}) == Item::exit);
static_assert(ui::homeArrangement(590) == 1);
static_assert(ui::homeRows[3].slots[0] == ui::HomeSlot::DATA);
static_assert(ui::actionSlots[1] == ui::HomeSlot::SETTINGS);
static_assert(apple::Target(apple::Play, 0, -1, {false,true,false,true}) == apple::Imports);
static_assert(apple::Target(apple::ShowAbout, 1, 0, {false,true,false,false}) == apple::ShowHelp);
static_assert(ui::homeItem(ui::HomeAction::Help, false).box.x == 80);
''', encoding="utf8")
            subprocess.run(["c++", "-std=c++20", "-fsyntax-only", "-I.", "-I" + str(ROOT.parent),
                            "-I" + str(ROOT.parent / "game"), "probe.cpp"], cwd=root, check=True)

    @unittest.skipUnless(shutil.which("javac") and shutil.which("java"), "requires JDK")
    def test_android_settings_contract(self):
        src = ROOT.parent / "game/ports/android/app/src"
        if not src.is_dir():
            self.skipTest("Standalone launcher checkout")
        java = "java/org/pal4/port"
        with tempfile.TemporaryDirectory() as temp:
            subprocess.run(["javac", "-encoding", "UTF-8", "-d", temp,
                            ROOT / "ports/android/tests/LauncherSettingsContract.java",
                            ROOT / "ports/android" / java / "LauncherSettings.java",
                            src / "main" / java / "RenderSettings.java",
                            src / "main" / java / "SceneSamples.java",
                            src / "vulkan" / java / "CombatTiltGesture.java"], check=True)
            subprocess.run(["java", "-cp", temp, "org.pal4.port.LauncherSettingsContract"], check=True)

    def test_invalid_specs_fail_before_writing(self):
        for edit in (lambda s: s["layout"]["rows"].pop(3),
                     lambda s: s["dataMenu"].pop(),
                     lambda s: s["layout"]["rows"][2]["slots"].append("unbound"),
                     lambda s: s["layout"]["rows"][-1]["slots"].append("exit"),
                     lambda s: s["layout"].update(height=400),
                     lambda s: s["layout"].update(stackWidth=300),
                     lambda s: s["layout"]["header"].update(version=[72, 30, 200, 56]),
                     lambda s: s.update(versionLines=["{platform}  {port}"])):
            broken = copy.deepcopy(self.spec)
            edit(broken)
            with self.assertRaises(ValueError):
                self.bindings(broken)

    def test_native_entry_points_consume_the_model(self):
        # Generation freshness alone cannot catch an adapter reverting to a
        # private grid. Native input/painting is covered by the host tests.
        hosts = {
            "windows/launcher.cpp": ("ui::homeItems", "ui::homeVersions(", "ui::dataChoices"),
            "apple/apple_launcher.mm": ("ui::homeItems", "ui::homeVersions(", "ui::dataChoices",
                                        "ui::layoutHome(", "PAL4SettingsView", "ExportSaves(", "HasBackgroundSave("),
            "apple/apple_settings.mm": ("spec::rows", "spec::sections"),
            "android/java/org/pal4/port/LauncherSettingsDialog.java": ("LauncherSettings item : ROWS",),
            "switch/pages.h": ("ui::homeItems", "ui::homeVersions(", "ui::dataChoices"),
            "switch/launcher_tap.h": ("ui::homeItems", "ui::moveHome("),
            "linux/desktop.py": ("ui.HOME_ITEMS", "ui.HOME_ROWS", "ui.home_versions(", "ui.DATA_CHOICES"),
            "android/java/org/pal4/port/ImportGuide.java": ("LauncherUi.DATA_CHOICES",),
            "android/java/org/pal4/port/AndroidLauncherView.java": ("HOME_ROWS", "homeItem(", "homeVersions("),
        }
        for host, bindings in hosts.items():
            with self.subTest(host=host):
                code = (ROOT / "ports" / host).read_text(encoding="utf8")
                for token in bindings:
                    self.assertIn(token, code, f"{host} bypassed {token}")


if __name__ == "__main__":
    unittest.main()
