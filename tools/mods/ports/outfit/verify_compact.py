"""Reconcile the author's ZIP, native signed plans and two independent gameplay runs."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import zipfile
import zlib

from convert import EXPECTED

PORTS = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(PORTS), str(PORTS.parent/"actors"), str(PORTS.parent/"dev")]
from signed_assets import signed_assets
from verify_swim import compare, check


def read(path):
    return json.loads(path.read_bytes())


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def archive_map(host, root, members):
    lib = root/"library"
    plan = json.loads(subprocess.check_output([host, "plan", lib, root/"trust.json", root/"profile.json"]))["data"]
    lock = plan["lock"]
    resources = {}
    total = 0
    for owner in members:
        total += (lib/(owner+".p4mod")).stat().st_size
        for key, data in signed_assets(lib, lock, owner).items():
            check(key not in resources and lock["resources"][key] == owner, key)
            check(data[:4] == b"P4Z1", key)
            size = int.from_bytes(data[4:8], "little")
            check(0 < size <= 32 << 20, key)
            stream = zlib.decompressobj()
            value = stream.decompress(data[8:], size+1)
            check(stream.eof and not stream.unused_data and len(value) == size, key)
            resources[key] = digest(value)
    return total, resources, plan["lockSha256"]


def verify(a):
    with a.source.open("rb") as f:
        check(hashlib.file_digest(f, "sha256").hexdigest() == EXPECTED, "wrong author release")
    with zipfile.ZipFile(a.source) as source:
        expected = {"actors/"+name.lower().split("/", 1)[1]: digest(source.read(name))
                    for name in source.namelist() if name.lower().startswith("gamedata/")}
    report = read(a.compact/"report.json")
    original = Path(read(a.work/"result.json")["workRoot"])
    before, shards, _ = archive_map(a.host, original, report["sourceMembers"])
    after, merged, lock = archive_map(a.host, a.compact, [report["id"]])
    check(len(expected) == 122 and expected == shards == merged, "resource bytes changed")
    check(after == report["signedBytes"] < before and lock == report["lock"], "stale compact report")
    frames = {}
    for model in ("106", "107"):
        old = read(a.previous/("enabled-"+model)/"proof.json")
        now = read(a.live/("enabled-"+model)/"proof.json")
        check(now["lock"] == lock and now["owner"] == report["id"], "wrong live package")
        for key, other in (("previous", old), ("disabled", read(a.live/("disabled-"+model)/"proof.json"))):
            baseline = now if key == "previous" else read(a.live/("base-"+model)/"proof.json")
            diff = compare(baseline, other)
            check(all(diff[k]["pixels"] == 0 for k in ("field","battle")), str(diff))
            frames[model+"-"+key] = diff
    return dict(before=before, after=after, reductionPercent=round(100*(1-after/before), 2),
                keys=len(merged), unique=len(set(merged.values())), lock=lock, frames=frames, sha256=merged)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for key in ("source", "host", "compact", "work", "previous", "live"):
        p.add_argument("--"+key, type=Path, required=True)
    print(json.dumps(verify(p.parse_args()), indent=2))
