"""Compare actual S1 resource owners and digests before, during and after replacement."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent
KEY = "presentation/services"


def verify(host, root):
    base = HERE.parent / "combat/pal4.base/content/presentation.txt"
    extra = HERE / "demo.presentation/content/services.txt"
    expected = [("pal4.base", base), ("demo.presentation", extra), ("pal4.base", base)]
    receipts = []
    with subprocess.Popen([host, "session", root / "library", root / "trust.json"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        def read():
            result = json.loads(proc.stdout.readline())
            if not result["ok"]:
                raise RuntimeError(result["error"])
            return result["data"]
        def send(op, **kwargs):
            proc.stdin.write(json.dumps(dict(op=op, **kwargs)).encode() + b"\n")
            proc.stdin.flush()
            return read()
        if read()["protocol"] != 1:
            raise ValueError("unexpected host protocol")
        for index, (owner, path) in enumerate(expected):
            profile = {"base":"pal4.base", "enabled":["demo.presentation"] if index == 1 else []}
            status = send("activate", profile=profile, request="presentation-"+str(index))
            handle = send("resource", key=KEY)
            actual = send("read", handle=handle)["sha256"]
            if (status["lock"]["resources"][KEY] != owner or handle["source"] != owner or
                    actual != hashlib.sha256(path.read_bytes()).hexdigest()):
                raise ValueError("content owner or digest mismatch")
            receipts.append({"source":owner, "lock":status["lockSha256"], "sha256":actual})
        send("stop")
        proc.stdin.close()
        if proc.wait(timeout=10) or receipts[0] != receipts[2]:
            raise ValueError("base lock or resource not restored")
    print(json.dumps(receipts))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--root", type=Path, required=True, help="four directory from catalog.py")
    args = parser.parse_args()
    verify(args.host, args.root)
