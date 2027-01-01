"""Verify one trusted S0 bundle on a native host and optionally under AArch64 QEMU."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import platform
import statistics
import subprocess
import tempfile
import time


def require(value, reason):
    if not value:
        raise ValueError(reason)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prepare_swaps(bundle, output):
    # Negative controls are derived from revision B; never change either input.
    edited = bundle.parent / "edited" / "rules.p4s0"
    a, b = bundle.read_bytes(), edited.read_bytes()
    split_a = 8 + int.from_bytes(a[4:8], "little")
    split_b = 8 + int.from_bytes(b[4:8], "little")
    require(a[8:split_a] != b[8:split_b] and a[split_a:] != b[split_b:],
            "both author languages must change")
    fixtures = output / "swaps"
    fixtures.mkdir()
    (fixtures / "a").write_bytes(a)
    (fixtures / "b").write_bytes(b)
    (fixtures / "bad-wasm").write_bytes(b[:8] + b"!" + b[9:])
    (fixtures / "bad-init").write_bytes(b + b'\n;throw Error("staging failure")')
    (fixtures / "no-entry").write_bytes(b + b'\n;pulse = undefined;')
    return fixtures.resolve()


def check_swaps(command, directory):
    order = ["a", "bad-wasm", "bad-init", "b", "no-entry", "a"]
    result = subprocess.run([*command, "--swap", *(str(directory / key) for key in order)],
                            check=True, capture_output=True, timeout=60)
    for diagnostic in (b"malformed Wasm binary", b"staging failure", b"missing pulse"):
        require(diagnostic in result.stderr, "wrong swap rejection: " + diagnostic.decode())
    rows = []
    for line in result.stdout.decode().splitlines():
        generation, accepted, values = line.split(" ", 2)
        rows.append([int(generation), int(accepted), *json.loads(values)])
    # generation, accepted, instance-local count, TS answer, Wasm answer.
    require(rows == [[1, 1, 1, 33, 119], [1, 0, 2, 33, 119], [1, 0, 3, 33, 119],
                     [2, 1, 1, 31, 115], [2, 0, 2, 31, 115], [3, 1, 1, 33, 119]],
            f"incorrect in-process activation: {rows}")
    return rows


def stress(exe, fixtures):
    # A wall-clock sanity check, not an editor or frame-time benchmark.
    command = [str(exe.resolve()), "--swap", *(["a", "b"] * 100)]
    expected = [f"{i+1} 1 " + ("[1,33,119]" if i % 2 == 0 else "[1,31,115]") for i in range(200)]
    elapsed = []
    for _ in range(5):
        start = time.perf_counter()
        p = subprocess.run(command, cwd=fixtures, check=True, capture_output=True, timeout=60)
        elapsed.append((time.perf_counter() - start) * 1000)
        require(p.stdout.decode().splitlines() == expected, "activation stress diverged")
    return dict(prebuiltPerRun=200, processMs=elapsed, medianAmortizedMs=statistics.median(elapsed) / 200)


def verify(report):
    # Deliberately independent from the emitted host and the two observers.
    base = [10, 10, 6, 21, 9, 9, 6]
    require(report["baseline"] == base == report["restored"], "baseline or detach differs")
    require(report["hooked"] == [33, 33, 48, 46, 119, 119, 736], "wrong observed results")
    require(report["rejected"] is True and report["recovered"] == 119, "bad handler leaked")
    expected = [
        (1, 12, 10, 33), (1, 12, 10, 33),
        (2, 1, 1, 14), (2, 2, 16, 30), (2, 3, 33, 48),
        (3, 12, 21, 46),
        (101, 12, 9, 119), (101, 12, 9, 119),
        (102, 1, 1, 104), (102, 2, 106, 314), (102, 3, 317, 736),
        (101, 12, 9, 119),
    ]
    actual = [(e["id"], e["input"], e["original"], e["result"]) for e in report["trace"]]
    require(expected == actual, "lost internal call or incorrect order")
    targets = [(1, "defend"), (2, "sum"), (3, "captured"), (101, "armor"), (102, "chain")]
    require([(e["id"], e["name"]) for e in report["catalog"]] == targets, "wrong targets")
    for e in report["catalog"]:
        source = "rules.ts" if e["id"] < 100 else "rules.c"
        require(e["source"] == source, "wrong source")
        lines = Path(__file__).with_name(source).read_text(encoding="utf-8").splitlines()
        require(1 <= e["line"] <= len(lines) and e["name"] + "(" in lines[e["line"] - 1],
                "broken source map")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("native", type=Path)
    parser.add_argument("--arm", type=Path, help="Linux/aarch64 ELF (WSL on Windows)")
    parser.add_argument("--distro", default="Ubuntu")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    bundle = args.bundle.resolve(strict=True)
    sha = digest(bundle)
    fixtures = prepare_swaps(bundle, args.output)
    targets = [("native", args.native, [str(args.native.resolve()), str(bundle)], fixtures)]
    if args.arm:
        wsl = ["wsl.exe", "-d", args.distro, "--exec"] if platform.system() == "Windows" else []

        def linux(path):
            resolved = str(path.resolve(strict=True))
            if not wsl:
                return resolved
            return subprocess.run(wsl + ["wslpath", "-u", resolved], check=True,
                                  capture_output=True, timeout=30).stdout.decode().strip()

        with args.arm.open("rb") as stream:
            header = stream.read(20)
        require(header[:6] == b"\x7fELF\x02\x01" and header[18:20] == b"\xb7\0", "not AArch64")
        command = wsl + ["qemu-aarch64-static", "-L", "/usr/aarch64-linux-gnu",
                         linux(args.arm), linux(bundle)]
        targets.append(("linux-arm64-qemu", args.arm, command, PurePosixPath(linux(fixtures))))

    results = {"bundleSha256": sha, "editedSha256": digest(fixtures / "b"),
               "native": platform.platform(), "runs": {}}
    baseline = None
    for name, binary, command, fixture_dir in targets:
        for i in (1, 2):
            result = subprocess.run(command, check=True, capture_output=True, timeout=45)
            report = json.loads(result.stdout)
            verify(report)
            require(digest(bundle) == sha, "bundle changed between runs")
            if baseline is None:
                baseline = report
            require(baseline == report, "cross-process / cross-architecture difference")
            (args.output / f"{name}-{i}.json").write_text(
                json.dumps(report, indent=2) + "\n", encoding="utf-8")
        rows = check_swaps(command[:-1], fixture_dir)
        (args.output / f"{name}-swap.json").write_text(json.dumps(rows) + "\n", encoding="utf-8")
        results["runs"][name] = {"hostSha256": digest(binary), "matchingRuns": 2,
                                 "inProcessActivations": 3, "keptOldAfterRejection": 3}

    # A malformed envelope must never produce a success record.
    with tempfile.TemporaryDirectory(dir=args.output) as tmp:
        broken = Path(tmp) / "short.p4s0"
        broken.write_bytes(bundle.read_bytes()[:12])
        failure = subprocess.run([str(args.native.resolve()), str(broken)], capture_output=True, timeout=10)
        require(failure.returncode != 0 and b"bad fixture size" in failure.stderr,
                "short bundle was accepted or host crashed")
    results.update(truncatedRejected=True, matched=True, events=len(baseline["trace"]))
    results["nativeSwapStress"] = stress(args.native, fixtures)
    (args.output / "report.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(results))


if __name__ == "__main__":
    main()
