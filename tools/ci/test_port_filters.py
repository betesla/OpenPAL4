"""Keep port-only changes isolated without skipping shared runtime builds."""
from fnmatch import fnmatchcase
from pathlib import Path
import re
import unittest


class PortFilters(unittest.TestCase):
    ports = ("android", "switch", "windows", "linux")

    def setUp(self):
        workflows = Path(__file__).resolve().parents[2] / ".github/workflows"
        self.paths = {}
        for port in self.ports:
            workflow = (workflows / f"vk-{port}.yml").read_text(encoding="utf-8")
            # These path lists only use literals, filename globs and directory/**.
            paths = workflow.split("    paths:\n", 1)[1].split("  workflow_dispatch:", 1)[0]
            self.paths[port] = re.findall(r"^      - '([^']+)'$", paths, re.MULTILINE)

    def targets(self, path):
        result = set()
        for port, rules in self.paths.items():
            for rule in rules:
                if fnmatchcase(path, rule.lstrip("!")):
                    if rule.startswith("!"):
                        result.discard(port)
                    else:
                        result.add(port)
        return result

    def test_port_changes(self):
        for port in self.ports:
            directory = "windows_vulkan" if port == "windows" else port
            for path in (f"game/ports/{directory}/src/main.cpp", f"launcher/{port}/view",
                         f"launcher/versions/{port}.txt"):
                self.assertEqual(self.targets(path), {port}, path)
        self.assertEqual(self.targets("launcher/versions/android-code.txt"), {"android"})
        self.assertEqual(self.targets("launcher/versions/ios.txt"), set())
        self.assertEqual(self.targets("game/ports/macos/player_host.cpp"), set())

    def test_shared_changes(self):
        for path in ("game/core/runtime.cpp", "game/ports/cmake/common.cmake",
                     "game/ports/common/icon.png", "launcher/core/update_manifest.cpp",
                     "launcher/versions/core.txt", "launcher/build_info.cmake", "launcher/ui/home.json"):
            self.assertEqual(self.targets(path), set(self.ports), path)
