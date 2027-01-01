"""Independent regressions for author identity, capability recipes and profile construction."""
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))
from assemble import BASE, add_batch_policy, port_manifest, read, verify_edition
from matrix import installation
from upgrade_catalog import revisions


class EditionTests(unittest.TestCase):
    def test_multi_author_indirect_dependencies(self):
        entries = {
            "story": {"requires": {"packages": {BASE:"*", "wardrobe":"*"},
                                    "interfaces":{"render.material":"*","director":"*"}}},
            "wardrobe": {"requires":{"packages":{"hero":"*", "material":"*"}}},
            "hero": {},
            "material":{"provides":{"render.material":{}}},
            "director":{"provides":{"director":{}}, "requires":{"packages":{"hero":"*"}}},
        }
        self.assertEqual(installation(entries,["story"]),["hero","material","wardrobe","director","story"])
        entries["hero"]["requires"]={"packages":{"story":"*"}}
        with self.assertRaisesRegex(ValueError,"cycle"):
            installation(entries,["story"])
        del entries["hero"]
        with self.assertRaisesRegex(ValueError,"missing"):
            installation(entries,["story"])

    def test_revision_pins_only_verified_existing_dependencies(self):
        row=dict(author="Original",version="1.0.0",sourceKey="key",sha256="a"*64)
        source=dict(id="author.body",version="1.0.0",origin=dict(id="author.body",**row),
                    requires={"packages":{"author.base":"1.0.0"}})
        edition=dict(row,portEdition=dict(version="1.0.1",pins={"author.base":"1.0.1"}))
        revised=port_manifest(source["id"],source,edition)
        self.assertEqual(revised["version"],"1.0.1")
        self.assertEqual(revised["origin"]["version"],"1.0.0")
        self.assertEqual(revised["requires"]["packages"]["author.base"],"1.0.1")
        self.assertEqual(source["requires"]["packages"]["author.base"],"1.0.0")
        for version,pins in [("0.9.9",{}),("1.0.0",{}),("1.0.1",{"unknown":"1.0.1"})]:
            with self.assertRaises(ValueError):
                port_manifest(source["id"],source,dict(row,portEdition=dict(version=version,pins=pins)))

    def test_update_cannot_rebind_a_released_version_or_credit(self):
        row=dict(version="0.9.9", origin={"author":"Original"}, key="signer", digest="abc")
        old={"demo":row}
        for wrong in (dict(key="newkey"), dict(origin={"author":"Different"}),
                      dict(digest="changed"), dict(version="0.9.8",digest="other"),
                      dict(version="0.10.0")):
            with self.subTest(wrong=wrong), self.assertRaises(ValueError):
                revisions(old,{"demo":dict(row,**wrong)})
        self.assertEqual(revisions(old,{"demo":dict(row,version="0.10.0",digest="changed")}),
                         {"demo":["0.9.9","0.10.0"]})

    def test_distinct_source_and_port_versions(self):
        row=dict(author="Original author",version="0.1.6",sourceKey="source",sha256="a"*64)
        manifest=dict(id="author.story",author=row["author"],version="0.2.1",legacyPortVersion="0.2.0",
                      origin=dict(id="author.story",**row))
        verify_edition(manifest["id"],manifest,row)
        for wrong in (dict(version="0.1.9"),dict(author="signer"),dict(origin={}),
                      dict(origin=dict(manifest["origin"],sourceKey="signer"))):
            with self.assertRaises(ValueError):
                verify_edition(manifest["id"],{**manifest,**wrong},row)

    def test_private_database_enables_only_requested_event(self):
        row=dict(sha256="0"*64)
        recipe=dict(**row, policy={"snapshotEvents":[6]})
        spec=dict(id="author.rules", version="1.2.0", resources={"rules/database/version":"content/data.json"},
                  requires=dict(capabilities=["vk.rules.database@2","vk.save.branch@1"]))
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)
            (path/"content").mkdir()
            with self.assertRaises(ValueError):
                add_batch_policy(path,spec,dict(sha256="1"*64),recipe)
            add_batch_policy(path,spec,row,recipe)
            self.assertIn("vk.combat.policy@1",spec["requires"]["capabilities"])
            self.assertEqual(read(path/spec["resources"]["rules/combat-policy/author.rules"]),
                             {"schema":1,"parents":{"author.rules":"1.2.0"},"snapshotEvents":[6]})
            with self.assertRaises(ValueError):
                add_batch_policy(path,spec,row,recipe)


if __name__=="__main__":
    unittest.main()
