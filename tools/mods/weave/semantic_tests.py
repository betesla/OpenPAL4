"""Pure-Python checks: no C++ compiler, game assets, or compiled SDK required."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import semantic_scan
from semantic_build import digest, short_name, site
from semantic_sdk import check, compare, qualifies, report


def row():
    return dict(id="123", line=8, signature="ns::X::Get(int)const", source="game/x.cpp",
                platforms=["android", "windows"], sites={"enter": {}, "exit": {}},
                frame=dict(phases=["before", "replace"], replace=True, fingerprint="v2"),
                contract=dict(parameters=["int"]), replace=False, **{"return": "int"})


def definition():
    return dict(start=60, body=97, line=7, bodyLine=8, name="Get", owner="X",
                platforms=["windows"], constMethod=True, kind="CXX_METHOD", literal=True,
                parameters=[dict(spelling="int", canonical="int")], result=dict(kind="INT"))


def sample(r, defs):
    data = dict(definitions=defs, platforms=r["platforms"], observed=["windows"])
    catalog = json.dumps(dict(functions=[r])).encode()
    return dict(format=1, complete=True, catalogHash=digest(catalog), changed=[],
                translationUnits=[dict(tu=r["source"], platform=p) for p in data["platforms"]],
                files={r["source"]: data}, sites={r["id"]: site(r, data, False)}), catalog


class SemanticTests(unittest.TestCase):
    def test_transitive_invalidation(self):
        with tempfile.TemporaryDirectory() as work:
            root=Path(work)
            files={"x.cpp":b'#include "src/y.h"', "src/y.h":b'#include <z.h>', "z.h":b"changed", "stable.cpp":b""}
            for path,source in files.items():
                (root/path).parent.mkdir(parents=True,exist_ok=True)
                (root/path).write_bytes(source)
            records={path:dict(sourceHash=digest(source)) for path,source in files.items()}
            records["z.h"]["sourceHash"]=digest(b"previous")
            prior=root/"db.json"
            prior.write_text(json.dumps(dict(files=records)),encoding="utf8")
            with patch.object(semantic_scan,"ROOT",root):
                self.assertEqual(semantic_scan.invalidated(files,prior),{"x.cpp","src/y.h","z.h"})

    def test_retained_legacy_fingerprint(self):
        db,baseline=sample(row(),[definition()])
        site_row=db["sites"]["123"]
        site_row["fingerprint"]="p3"
        self.assertEqual(compare(db,baseline)["lostFrameFingerprints"],["123"])
        site_row["compatibleFingerprints"]=["v2"]
        self.assertEqual(compare(db,baseline)["lostFrameFingerprints"],[])

    def test_cpp_names(self):
        self.assertEqual(short_name("n::(anonymous)::X::operator()(void(*)(A::B))const"), "operator()")
        self.assertEqual(short_name("n::x(A&)::(anonymous)::Queue::local::Run(B&&)"), "Run")

    def test_const_overload_and_platform(self):
        d = definition()
        db, catalog = sample(row(), [dict(d, body=181, constMethod=False), d])
        check(db, catalog)
        link = db["sites"]["123"]
        self.assertEqual(link["definitionIndices"], [1])
        self.assertTrue(qualifies(link, "unresolved"))  # no Android witness
        self.assertTrue(qualifies(link, "unresolved", "android"))
        self.assertFalse(qualifies(link, "unresolved", "windows"))
        stats = report(db)
        self.assertEqual(stats["sdk"]["replace"], 1)
        self.assertEqual(stats["sdk"]["v1Replace"], 0)
        self.assertEqual(stats["platforms"]["android"]["witnessed"]["replace"], 0)
        link["fingerprint"] = "stale"
        with self.assertRaisesRegex(ValueError, "catalog drift"):
            check(db, catalog)

    def test_ambiguous_and_moved(self):
        d = definition()
        db, _ = sample(row(), [dict(d, body=181), d])
        self.assertEqual(db["sites"]["123"]["status"], "ambiguous")
        r = dict(row(), line=2)
        self.assertEqual(site(r, dict(definitions=[d]), True)["status"], "relocated-hint")

    def test_retired_and_declared_result(self):
        for key, sig in (("ec48d437fc444173", "catch()"), ("d758bc0b63a7b4c4", "catch(const std::exception&)")):
            r = dict(row(), id=key, source="game/app/sdl/main.cpp", signature=sig)
            db, catalog = sample(r, [])
            check(db, catalog)
            self.assertEqual(report(db)["sdk"]["active"], 0)
        r = dict(row(), id="5cb789ace7157699", signature="X::Fill(int)")
        r["return"] = "constructor/destructor"
        db, catalog = sample(r, [dict(definition(), name="Fill")])
        check(db, catalog)
        self.assertFalse(db["sites"][r["id"]]["lifecycle"])

    def test_fail_closed(self):
        db, catalog = sample(row(), [definition()])
        with self.assertRaisesRegex(ValueError, "hash mismatch"):
            check(db, catalog + b" ")
        db["translationUnits"].pop()
        with self.assertRaisesRegex(ValueError, "TU graph"):
            check(db, catalog)

    def test_migration_uses_union(self):
        db, _ = sample(row(), [definition()])
        old = dict(row(), replace=True, frame={}, sites={"replace": {}})
        baseline = json.dumps(dict(functions=[old, dict(old, id="456")])).encode()
        delta = compare(db, baseline)
        self.assertEqual(delta["removed"], ["456"])
        self.assertEqual(delta["lostReplace"], [])
        self.assertEqual(delta["gainedReplace"], [])


if __name__ == "__main__":
    unittest.main()
