"""Source contract, not a substitute for iOS/macOS pairing and transfer QA."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[4]

class AppleLanContract(unittest.TestCase):
    def test_service_and_lifecycle(self):
        base = ROOT / "launcher/ports/apple"
        source = (base / "apple_lan.mm").read_text(encoding="utf8")
        host = (base / "apple_launcher.mm").read_text(encoding="utf8")
        for call in ("discover", "pair", "confirm", "forget", "fetchData", "sync", "cancel", "pause", "resume"):
            self.assertIn("->" + call + "(", source)
        self.assertIn("[_lan pause]", host)
        self.assertIn("[self->_lan resume]", host)
        self.assertIn("pal4_add_lan(pal4_apple_launcher)", (base / "launcher.cmake").read_text())
        for platform in ("ios", "macos"):
            self.assertIn("NSLocalNetworkUsageDescription", (ROOT / f"game/ports/{platform}/Info.plist.in").read_text(encoding="utf8"))

if __name__ == "__main__":
    unittest.main()
