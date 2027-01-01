"""Signed stream-index capacity check. No audio assets and no playback claims."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

OWNER = "test.stream_capacity"
COUNT = 7101


def require(ok, message):
    if not ok:
        raise ValueError(message)


def validate(result, digest, resources):
    reply = json.loads(result)
    require(reply["ok"], str(reply.get("error")))
    doc = reply["data"]
    require(doc["id"] == OWNER and doc["digest"] == digest and doc["resources"] == resources,
            "host did not verify every descriptor and its owner")


def run(a):
    sys.path.insert(0, str(a.sdk.resolve(strict=True)))
    import build
    require(Path(build.__file__).resolve() == (a.sdk / "build.py").resolve(), "unexpected SDK")
    require(not a.out.resolve().is_relative_to(Path(__file__).resolve().parents[4]),
            "use a fresh private location outside the worktree")
    a.out.mkdir(parents=True, exist_ok=False)
    # Limit the test to archive shape. Each entry names a virtual block, not a playable clip.
    resources = {f"stream/palsound/test{i:05}.wav": f"content/b/{i}.json" for i in range(COUNT)}
    files = {path: build.encode(dict(schema=1, size=1, chunkSize=4 << 20,
                                     chunks=[hashlib.sha256(b"x").hexdigest()]))
             for path in resources.values()}
    files["mod.json"] = build.encode(dict(format=1, role="extension", id=OWNER, version="1.0.0",
        hostApi="^1.0.0", requires={"capabilities": ["vk.resource.overlay@1"]}, resources=resources))
    archive = a.out / "index.p4mod"
    trust = a.out / "trust.json"
    trust.write_bytes(build.encode({OWNER: build.sign("public", a.key).decode().strip()}))
    raw = build.archive(files, a.key)
    archive.write_bytes(raw)
    digest = hashlib.sha256(raw).hexdigest()
    result = subprocess.check_output([a.host, "inspect", archive, trust], timeout=60)
    validate(result, digest, resources)
    (a.out / "inspect.json").write_bytes(result)
    print("PASS", len(files), "signed members;", len(resources), "stream descriptors;", digest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("host", "sdk", "key", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    run(parser.parse_args())
