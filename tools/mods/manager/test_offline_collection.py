"""Small offline fixtures only. Real crypto/stream integration: see OFFLINE.md."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from manager import Manager, ManagerError, digest, atomic
from offline_collection import load, select, CREDIT

KEY = "4" * 64
DATA = b"one external block"


class FixtureManager(Manager):
    # Substitute only the host subprocess; exercise the real writer and block importer.
    def _call(self, op, archive, trust):
        item = json.loads(archive.read_bytes())
        if item["signature"] != json.loads(trust.read_bytes())[item["id"]]:
            raise ManagerError("fixture.invalid", "rejected by test host")
        if op == "inspect":
            return item
        assert op == "stream-plan"
        return {digest(DATA): len(DATA)}


class Tests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.manager = FixtureManager(self.root / "private", self.root / "unused")
        self.folder = self.root / "dist"
        (self.folder / "packages").mkdir(parents=True)
        (self.folder / "store").mkdir()
        self.block = self.folder / "store" / digest(DATA)
        self.block.write_bytes(DATA)
        self.rows = {}
        self.create("demo.a")
        self.create("demo.b", requires={"packages": {"demo.a": "^1.0.0"}})

    def create(self, name, signature=KEY, requires=None):
        origin = dict(id=name, name=name + " 外观", author="作者", version="0.9.0",
                      sourceKey="creator", sha256="e" * 64)
        entry = dict(origin=origin, version="1.0.0", requires=requires or {})
        data = json.dumps(dict(**entry, id=name, role="extension", signature=signature,
                               author=origin["author"], name=origin["name"], resources={"stream/file": "d"})).encode()
        (self.folder / "packages" / (name + ".p4mod")).write_bytes(data)
        self.rows[name] = dict(**entry, size=len(data), digest=digest(data), key=KEY)
        atomic(self.folder / "index.json", {"entries": self.rows})

    def chosen(self):
        return select(load(self.folder), ["demo.b"], {})

    def test_closure_exact_trust_and_shared_block(self):
        self.manager.install_collection(self.folder, self.chosen(), KEY)
        state = self.manager._state()
        self.assertIsNone(state["active"])
        self.assertEqual(set(state["installed"]), {"demo.a", "demo.b"})
        author, = state["authors"].values()
        self.assertEqual(author["packages"], ["demo.a", "demo.b"])
        self.assertFalse(author["prefixes"])
        row = state["installed"]["demo.b"]
        self.assertEqual(row["authorCredit"], "作者")
        self.assertIn(CREDIT, row["source"])
        self.assertEqual([p.read_bytes() for p in self.manager._blocks.path.iterdir()], [DATA])

    def test_transaction(self):
        self.manager.trust_package("demo", "demo.keep", "6"*64)
        state = self.manager._state()
        with self.assertRaises(ValueError):
            self.manager.install_collection(self.folder, self.chosen(), "6"*64)
        self.create("demo.b", signature="7"*64, requires={"packages": {"demo.a": "*"}})
        with self.assertRaises(ManagerError):
            self.manager.install_collection(self.folder, self.chosen(), KEY)
        self.create("demo.b", requires={"packages": {"demo.a": "*"}})
        self.block.write_bytes(b"x" * len(DATA))
        with self.assertRaises(ManagerError):
            self.manager.install_collection(self.folder, self.chosen(), KEY)
        self.assertEqual(state, self.manager._state())
        self.block.write_bytes(DATA)
        chosen = self.chosen()
        self.rows["demo.a"]["origin"]["author"] = "forged"
        atomic(self.folder / "index.json", {"entries": self.rows})
        with self.assertRaises(ValueError):
            self.manager.install_collection(self.folder, chosen, KEY)
        with self.assertRaises(ValueError):
            self.manager.install_collection(self.folder, self.chosen(), KEY)
        self.assertEqual(state, self.manager._state())

    def test_previous_pin(self):
        self.manager.trust_package("demo", "demo.b", "5"*64)
        state = self.manager._state()
        with self.assertRaises(ManagerError):
            self.manager.install_collection(self.folder, self.chosen(), KEY)
        self.assertEqual(state, self.manager._state())

    def test_selected_budget_and_alternatives(self):
        rows = {"a.x"+str(i): dict(size=1) for i in range(161)}
        self.assertEqual(1, len(select(rows, ["a.x0"], {})))
        with self.assertRaises(ValueError):
            select(rows, rows, {})
        rows = {k:dict(size=64 << 20) for k in list(rows)[:9]}
        with self.assertRaises(ValueError):
            select(rows, rows, {})
        rows = {"demo.a":dict(size=1, requires={"interfaces":{"type":"*"}}),
                "demo.b":dict(size=1, provides={"type":{}}), "demo.c":dict(size=1, provides={"type":{}})}
        with self.assertRaises(ValueError):
            select(rows, ["demo.a"], {})
        self.assertEqual({"demo.a","demo.b"}, set(select(rows, ["demo.a","demo.b"], {})))
        self.rows.pop("demo.a")
        with self.assertRaises(ValueError):
            select(self.rows, ["demo.b"], {})


if __name__ == "__main__":
    unittest.main()
