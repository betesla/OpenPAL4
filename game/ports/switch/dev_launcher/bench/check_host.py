"""Exercise SD import, resume and error gates using a host build of hub.cpp."""
from pathlib import Path
import hashlib
import subprocess
import sys
import tempfile
from fixtures import hub_inputs, prepare


def main(hub):
    with tempfile.TemporaryDirectory() as scratch:
        root = Path(scratch)
        sd = root / "test-sd"
        prepare(sd, [])
        subprocess.run([hub, sd], check=True)

        def check_next(expected=None, bad=False):
            proc = subprocess.run([hub, "--next", root], capture_output=True, text=True)
            if (proc.returncode != 0) != bad or (expected and not proc.stdout.endswith(expected + "\n")):
                raise AssertionError((proc.stdout, proc.stderr))

        plan = root / "plan.txt"
        plan.write_text("import load\nbase before\nrun after\n")
        check_next("import load")
        (root / "load.txt").write_text("SAMPLED partial_route code=5 Q01/Q01\n")
        check_next("Stopped: incomplete or failed case. Check report.")
        (root / "load.txt").write_text("PASS\nOK\n")
        check_next("base before")
        for status in ("handoff\n", "handoff\nrunning\n", "FAIL\n", "SAMPLED\n", "FAIL code=5\n"):
            (root / "before.txt").write_text(status)
            check_next("Stopped: incomplete or failed case. Check report.")
        (root / "before.txt").write_text("handoff\nOK frames=30\n")
        check_next("run after")
        (root / "before.txt").write_text("handoff\nSAMPLED partial_route code=5 Q01/Q01\n")
        check_next("run after")
        (root / "after.txt").write_text("OK\n")
        check_next("QA plan complete. Press + to exit.")
        for invalid in ("run ../data", "base request", "import plan", "run status", "run", "unknown case"):
            plan.write_text(invalid)
            check_next(bad=True)
        inputs = root / "inputs"
        (inputs / "runs/test").mkdir(parents=True)
        files = {"runs/test/options.txt": b"load 89 42 0 0 0\n", "plan.txt": b"run test\n"}
        for name, data in files.items():
            (inputs / name).write_bytes(data)
        manifest = "".join(f"{hashlib.sha256(data).hexdigest()}  {name}\n" for name, data in files.items())
        (inputs / "inputs.txt").write_text(manifest)
        output = root / "seeded"
        subprocess.run([hub, "--seed", inputs, output], check=True)
        assert all((output / p).read_bytes() == b for p, b in files.items())
        (output / "runs/test/runtime.log").write_text("not an input")
        (output / "cases").mkdir()
        prepare(output / "cases/load", [])
        (output / "plan.txt").write_text("import load\nrun test\n")
        packaged = root / "packaged"
        hub_inputs(output, packaged)
        assert not (packaged / "runs/test/runtime.log").exists()
        deployed = root / "deployed"
        subprocess.run([hub, "--seed", packaged, deployed], check=True)
        subprocess.run([hub, deployed / "cases/load"], check=True)
        assert (deployed / "plan.txt").read_bytes() == (output / "plan.txt").read_bytes()
        (output / "plan.txt").write_bytes(files["plan.txt"])
        for i, error in enumerate((manifest.replace("runs/test/", "runs/../"),
                                   manifest.replace("runs/test/", "bin/"), "0" + manifest,
                                   manifest + "unexpected", manifest.splitlines()[0])):
            fresh = root / f"broken{i}"
            (inputs / "inputs.txt").write_text(error)
            proc = subprocess.run([hub, "--seed", inputs, fresh], capture_output=True)
            assert proc.returncode and not (fresh / "plan.txt").exists()
        # A hub restart with an existing plan must never reseed the files.
        subprocess.run([hub, "--seed", inputs, output], check=True)
        assert all((output / p).read_bytes() == b for p, b in files.items())


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
