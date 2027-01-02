"""Static platform contract; device discovery still requires real-device QA."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[4]

class LanAndroidContract(unittest.TestCase):
    def test_jni_commands_and_lifecycle_are_connected(self):
        base = ROOT / "launcher/ports/android"
        jni = (base / "jni/launcher_lan_jni.cpp").read_text(encoding="utf8")
        java = (base / "java/org/pal4/port/LauncherLan.java").read_text(encoding="utf8")
        activity = (base / "java/org/pal4/port/AndroidLauncherActivity.java").read_text(encoding="utf8")
        for name in ("create", "destroy", "snapshot", "configure", "command"):
            self.assertIn("LauncherLan_" + name, jni)
            self.assertIn(" " + name + "(", java)
        for action in ("discover", "pair", "confirm", "forget", "fetchData", "sync", "cancel", "pause", "resume"):
            self.assertIn("s." + action + "(", jni)
        self.assertIn("state.lan.pause()", activity)
        self.assertIn("state.lan.resume()", activity)
        self.assertIn("pal4_add_lan(pal4_launcher)", (base / "CMakeLists.txt").read_text())
        self.assertIn("android.permission.INTERNET", (ROOT / "game/ports/android/app/src/main/AndroidManifest.xml").read_text())

if __name__ == "__main__":
    unittest.main()
