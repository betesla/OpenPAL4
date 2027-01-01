"""P2 evidence gate: compare stock artifacts, semantic coverage and both signed runs."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys


def check(ok, label):
    if not ok:
        raise ValueError(label)


def read(path):
    return json.loads(path.read_bytes())


def stock(root, branches=False):
    old, new = root / "baseline", root / "after"
    for case in ("snapshot", "story", "presentation", "pal4_layer_archive_tests",
                 "pal4_layer_trade_tests", "pal4_formation_rules_tests", "pal4_portable_script_stack_tests"):
        original = (old / (case + ".log")).read_bytes()
        observed = (new / (case + ".log")).read_bytes()
        if branches and case == "snapshot":
            line, _, observed = observed.partition(b"\n")
            check(line.rstrip(b"\r") == b"PASS legacy and compatible DAT retained, missing map -> base progress -> exact reattach",
                  "missing additional slot test")
        check(original and b"usage:" not in original.lower() and original == observed, case)
    slots = (old / "slots.txt").read_text().splitlines()
    check(len(slots) == len(set(slots)) and slots, "missing or duplicate slots")
    names = set()
    for row in slots:
        name, digest = row.split()
        check(re.fullmatch(r"\d+\.(dat|png)", name) and name not in names, "slot name")
        names.add(name)
        for side in (old, new):
            actual = hashlib.sha256((side / "archive/save" / name).read_bytes()).hexdigest()
            check(actual == digest.lower(), f"{side}: {name}")
    directory = new/"archive/save"
    expected = set(names)
    if branches:
        expected.update({"12.dat","12.png",".12.dat.previous"})
        saved = list((directory/".pal4-branches").iterdir())
        check(len(saved)==2 and all(p.is_file() and not p.is_symlink() for p in saved) and
              {p.read_bytes() for p in saved} == {(new/"source/save/0.dat").read_bytes(),
                                                    (directory/"7.dat").read_bytes()}, "branch evidence")
        check((directory/"12.png").read_bytes()==(directory/"8.png").read_bytes() and
              (directory/"12.dat").read_bytes()!=(directory/".12.dat.previous").read_bytes(), "slot progress")
    check(expected == {p.name for p in directory.iterdir() if p.is_file()}, "unexpected save")
    a, b = read(old/"evidence.json"), read(root/"gpu/evidence.json")
    images = 0
    for profile in ("classic", "bloom", "halation"):
        for run in ("cold", "reopen"):
            prior = a[profile][run]["images"]
            current = b[profile][run]["images"]
            check(prior == current == b[profile]["cold"]["images"], f"{profile}/{run}")
            check(current["baseline"] == current["restored"], f"restore {profile}")
            if profile != "classic":
                check(current["baseline"] != current["post"], "post effect not visible")
            images += len(current)
    return dict(logs=7, saves=len(names), captures=images)


def probe(path):
    log = path.read_text(encoding="utf8")
    for token in ("PASS P2 variant", "PASS signed optional<record>", "PASS signed TS/Wasm object",
                  "PASS object generation expiry", "PASS object reattach"):
        check(token in log, f"{path}: {token}")
    ratios = {}
    for kind in ("fastjs", "fastwasm"):
        match = re.search(r"^P2\.9 probe\." + kind +
                          r" count=4096 scalarNs=(\d+) batchNs=(\d+) ", log, re.M)
        check(match and min(map(int, match.groups())) > 0, f"{path}: {kind}")
        ratios[kind] = int(match[1]) / int(match[2])
    return ratios


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("--layer-branches",action="store_true",help="Also require the isolated P3 save-branch cases")
    args = parser.parse_args()
    root = args.evidence
    report = read(root/"coverage.json")
    check(report["complete"] and not report["changed"] and not report["failed"], "semantic scan")
    check(report["catalogHash"] == hashlib.sha256((root/"w/functions.json").read_bytes()).hexdigest(),
          "stale semantic report")
    check(read(root/"w/breaking.json") == [] and not report["migration"]["lostReplace"], "ABI drift")
    pc, android = root/"pc-probe.log", root/"probe-android.log"
    parity = json.loads(subprocess.check_output(
        [sys.executable, "-B", Path(__file__).with_name("verify_frames.py"),
         root/"plan-pc.json", root/"plan-android.json", pc, android, root/"rebuilt.log", args.fixture]))
    print(json.dumps(dict(stock=stock(root,args.layer_branches), parity=parity, batchVsScalar=dict(windows=probe(pc),
                     android=probe(android)), gained=len(report["migration"]["gainedReplace"]),
                     active=report["sdk"]["active"], replace=report["sdk"]["replace"]), indent=2))


if __name__ == "__main__":
    main()
