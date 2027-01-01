"""Contract tests for the library's test-profile builder, not a second resolver."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from matrix import installation
from assemble import declare_assets


class Installation(unittest.TestCase):
    def test_work_from_either_member(self):
        group = dict(id="test.volumes", members=["lib.one", "lib.two"])
        data = {"lib.one": dict(work=group), "lib.two": dict(work=group)}
        for start in group["members"]:
            actual = installation(data, [start, start])
            self.assertCountEqual(actual, group["members"])
        del data["lib.two"]
        with self.assertRaisesRegex(ValueError, "incoherent work"):
            installation(data, ["lib.one"])

    def test_work_provider_includes_dependencies(self):
        group = dict(id="test.assets", members=["lib.a", "lib.b"])
        data = {
            "lib.a": dict(work=group, provides={"sample.api": {}}),
            "lib.b": dict(work=group, requires={"packages": {"lib.c": "*"}}),
            "lib.c": {},
            "client": dict(requires={"interfaces": {"sample.api": "*"}})
        }
        self.assertEqual(installation(data, ["client"]), ["lib.a", "lib.c", "lib.b", "client"])

    def test_cycle_is_not_a_work(self):
        rows = {"one": dict(requires={"packages": {"two": "*"}}),
                "two": dict(requires={"packages": {"one": "*"}})}
        with self.assertRaisesRegex(ValueError, "dependency cycle"):
            installation(rows, ["one"])

    def test_asset_declarations_do_not_elevate_optional_capabilities(self):
        source = {"resources": {"stream/actors/palactor/test/test.png": "content/body.json"},
                  "optional": {"capabilities": ["vk.wardrobe.texture@1"]}}
        declare_assets(source)
        declare_assets(source)
        self.assertEqual(source["requires"]["capabilities"], ["vk.resource.overlay@1"])
        self.assertEqual(source["optional"]["capabilities"], ["vk.wardrobe.texture@1"])
        script = {"entry": "src/main.ts"}
        declare_assets(script)
        self.assertNotIn("requires", script)


if __name__ == "__main__":
    unittest.main()
