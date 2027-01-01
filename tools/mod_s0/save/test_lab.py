import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

import lab


PRIVATE_DAT = None
TEMP_ROOT = None
EVIDENCE = None
REPORT = {}


class SaveLab(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="save-s0-", dir=TEMP_ROOT)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.base = PRIVATE_DAT.read_bytes() if PRIVATE_DAT else b"SYNTHETIC-DAT\x00\xff"
        self.b = b'B1\x00{"quest":"return-to-peak","step":7}'
        self.c = b"third-unknown\x00\xff" + bytes(range(255, -1, -1))
        self.files = {"base.dat": self.base, "state.json": json.dumps({
            "location": "base-village", "leader": "base-hero", "money": 1000,
            "items": ["base-herb"], "xp": 0, "snapshot": "base-v1"}).encode(),
            "A.bin": b"A1\x00" + json.dumps({"schema": 1, "base": "base-v1",
                "money_delta": 0, "operations": {}}).encode(), "B.bin": self.b,
            "third-unknown.bin": self.c}
        lab.commit(self.root / "source", self.files)

    def run_cli(self, *args):
        return subprocess.run([sys.executable, str(Path(lab.__file__)), *map(str, args)],
                              capture_output=True, text=True, check=True)

    def test_portable_branch_and_unknown_bytes(self):
        root = self.root / "source"
        _, files = lab.load(root)
        state = json.loads(files["state.json"])
        # Missing B: retain bytes without decoding. Base safely remains in village.
        self.assertEqual((state["location"], state["leader"]), ("base-village", "base-hero"))
        # A purchase is entirely isolated; a normal independent battle advances base.
        layer = json.loads(files["A.bin"][3:])
        layer.update(location="mod-map", leader="mod-hero")
        layer = lab.purchase(state, layer, "buy-1", 200, "sword")
        self.assertEqual(lab.purchase(state, layer, "buy-1", 200, "sword"), layer)
        with self.assertRaises(ValueError):
            lab.purchase(state, layer, "buy-1", 250, "sword")
        self.assertEqual(json.loads(files["state.json"]), state)
        active = lab.project(state, layer, True)
        self.assertEqual((active["view"]["money"], active["view"]["location"], active["view"]["leader"]),
                         (800, "mod-map", "mod-hero"))
        # The official rules accept a normal boss victory while the sword is equipped.
        # Only the independent receipt is applied, never the merged view.
        state = lab.base_victory(state, "normal-boss", 50)
        self.assertEqual(lab.base_victory(state, "normal-boss", 50), state)
        sealed_a = b"A1\x00" + json.dumps(layer).encode()
        files["A.bin"] = sealed_a
        files["state.json"] = json.dumps(state).encode()
        lab.commit(root, files)
        # Reload and progress with neither A nor B available. No layer decoder here.
        _, files = lab.load(root)
        state = json.loads(files["state.json"])
        absent = lab.project(state, None, False)
        self.assertEqual((absent["view"]["money"], absent["view"]["location"], absent["view"]["leader"],
                          absent["view"]["items"], absent["view"]["xp"]),
                         (1000, "base-village", "base-hero", ["base-herb"], 50))
        state = lab.base_victory(state, "next-battle", 15)
        files["state.json"] = json.dumps(state).encode()
        lab.commit(root, files)
        bundle = self.root / "slot.zip"
        self.run_cli("export", root, bundle)
        dest = self.root / "phone"
        self.run_cli("import", dest, bundle)
        _, restored = lab.load(dest)
        self.assertEqual(restored["B.bin"], self.b)
        self.assertEqual(restored["third-unknown.bin"], self.c)
        self.assertEqual(restored["base.dat"], self.base)
        loaded = json.loads(restored["state.json"])
        self.assertEqual((loaded["money"], loaded["xp"]), (1000, 65))
        self.assertEqual(loaded["victories"], {"normal-boss": 50, "next-battle": 15})
        # Missing A: ignore A-derived item and cost; reinstall accepts matching schema/baseline.
        self.assertEqual(restored["A.bin"], sealed_a)
        self.assertTrue(restored["A.bin"].startswith(b"A1\x00"))
        layer = json.loads(restored["A.bin"][3:])
        reenabled = lab.project(loaded, layer, True)
        self.assertEqual((reenabled["status"], reenabled["view"]["money"], reenabled["view"]["items"]),
                         ("active", 800, ["base-herb", "sword"]))
        self.assertEqual(reenabled["view"]["xp"], 65)
        self.assertEqual(reenabled["view"]["victories"], loaded["victories"])
        self.assertTrue(restored["B.bin"].startswith(b"B1\x00"))
        quest = json.loads(restored["B.bin"][3:])
        self.assertEqual(quest, {"quest": "return-to-peak", "step": 7})
        self.assertEqual(lab.project(loaded, layer, True, supported_schema=2)["status"], "version_or_baseline_mismatch")
        self.assertEqual(lab.project(dict(loaded, snapshot="base-v2"), layer, True)["status"],
                         "version_or_baseline_mismatch")
        poor = dict(loaded, money=100)
        paused = lab.project(poor, layer, True)
        self.assertEqual((paused["status"], paused["view"]["money"], paused["view"]["items"]),
                         ("insufficient_balance", 100, ["base-herb"]))
        if EVIDENCE:
            EVIDENCE.mkdir(parents=True, exist_ok=False)
            (EVIDENCE / "save").mkdir()
            (EVIDENCE / "save" / "0.dat").write_bytes(restored["base.dat"])
            sha = lab.digest
            REPORT.update({"source_generation": lab.load(root)[0], "import_generation": lab.load(dest)[0],
                      "dat_original_sha256": sha(self.base), "dat_roundtrip_sha256": sha(restored["base.dat"]),
                      "b_original_sha256": sha(self.b), "b_roundtrip_sha256": sha(restored["B.bin"]),
                      "b_reinstalled": quest,
                      "unknown_original_sha256": sha(self.c), "unknown_roundtrip_sha256": sha(restored["third-unknown.bin"]),
                      "active": active, "missing_layer": absent, "continued_base": loaded,
                      "reinstalled": reenabled, "poor_balance": paused,
                      "incompatible": lab.project(loaded, layer, True, supported_schema=2)})

    def test_interruption_and_corruption(self):
        root = self.root / "source"
        first, files = lab.load(root)
        # Exit the *child* after the next generation and temporary pointer
        # have been written. No Python cleanup or simulated exception path.
        failed = subprocess.run([sys.executable, "-B", "-c",
            "import lab,os,sys,pathlib; root=pathlib.Path(sys.argv[1]); "
            "files=lab.load(root)[1]; files['B.bin']=b'unpublished'; "
            "lab.commit(root,files,before_publish=lambda:os._exit(77))",
            str(root.resolve())], cwd=Path(lab.__file__).parent, timeout=30)
        self.assertEqual(failed.returncode, 77)
        self.assertEqual(lab.load(root), (first, files))
        second = lab.commit(root, files)
        (root / "generations" / second / "B.bin").write_bytes(b"corrupt")
        name, recovered = lab.load(root)
        self.assertEqual(name, first)
        self.assertEqual(recovered["B.bin"], self.b)
        bundle = self.root / "bad.zip"
        lab.export_bundle(root, bundle)
        with zipfile.ZipFile(bundle, "a") as archive:
            archive.writestr("unknown.bin", b"bad")
        target = self.root / "destination"
        with self.assertRaises(ValueError):
            lab.import_bundle(target, bundle)
        self.assertFalse(target.exists())
        with self.assertRaises(ValueError):
            lab.commit(root, {**files, "../escape": b"bad"})
        REPORT["fault_scenarios"] = dict(original_generation=first, interrupted_active=first,
                                         child_exit_before_publish=failed.returncode,
                                         corrupt_generation=second, recovered_generation=name,
                                         corrupt_bundle_rejected=True, unsafe_name_rejected=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--base-dat", type=Path, help="optional private input; read only")
    parser.add_argument("--temp-root", type=Path)
    parser.add_argument("--evidence", type=Path, help="new directory for evidence and recovered DAT")
    args = parser.parse_args()
    PRIVATE_DAT = args.base_dat
    TEMP_ROOT = args.temp_root
    EVIDENCE = args.evidence
    if TEMP_ROOT:
        TEMP_ROOT.mkdir(parents=True, exist_ok=True)
    result = unittest.main(argv=[sys.argv[0]], verbosity=2, exit=False).result
    if not result.wasSuccessful():
        sys.exit(1)
    if EVIDENCE:
        (EVIDENCE / "summary.json").write_text(json.dumps(REPORT, indent=2) + "\n", "utf-8")
