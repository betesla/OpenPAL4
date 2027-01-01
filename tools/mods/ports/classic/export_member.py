"""Export the signed M19 member named by an active runtime, checking its read receipt."""
import argparse
import json
from pathlib import Path
import struct
import subprocess

from xuliang import HERE, KEY, MOD, patch, sha


def member(archive, path):
    # build.py: signed P4MOD1 members; trust is checked by the CLI, not here.
    if not archive.startswith(b"P4MOD1\r\n") or len(archive) < 76:
        raise ValueError("not a P4MOD1 file")
    count, = struct.unpack_from("<I", archive, 8)
    offset = 12
    found = None
    if count > 4096:
        raise ValueError("member count")
    for _ in range(count):
        n, size = struct.unpack_from("<II", archive, offset)
        offset += 8
        if offset+n+size > len(archive)-64:
            raise ValueError("invalid member bounds")
        name = archive[offset:offset+n].decode("ascii")
        offset += n
        if path == name:
            if found is not None:
                raise ValueError("duplicate member")
            found = archive[offset:offset+size]
        offset += size
    if offset != len(archive)-64 or found is None:
        raise ValueError("missing member or invalid archive")
    return found


def export(host, root, original, output):
    if output.suffix.lower() != ".csb" or output.resolve().is_relative_to(HERE.parents[3]):
        raise ValueError("choose a new private .csb outside the worktree")
    expected, _ = patch(original.read_bytes())
    profile = json.loads((root/"profile.json").read_bytes())
    with subprocess.Popen([host, "session", root/"library", root/"trust.json"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as cli:
        def response():
            item = json.loads(cli.stdout.readline())
            if not item["ok"]:
                raise ValueError(item["error"])
            return item["data"]

        def send(op, **options):
            cli.stdin.write(json.dumps(dict(op=op, **options)).encode()+b"\n")
            cli.stdin.flush()
            return response()

        if response()["protocol"] != 1:
            raise ValueError("invalid protocol")
        state = send("activate", profile=profile, request="m19-export")
        handle = send("resource", key=KEY)
        if handle["generation"] != state["generation"] or handle["source"] != MOD:
            raise ValueError("wrong generation or selected provider")
        # The session exposes length+digest, never raw binary on a JSON line.
        receipt = send("read", handle=handle)
        data = member((root/"library"/(MOD+".p4mod")).read_bytes(), handle["path"])
        if data != expected or receipt != dict(bytes=len(data), sha256=sha(data)):
            raise ValueError("member differs from signed live read or anchored transformation")
        send("stop")
        cli.stdin.close()
        if cli.wait(timeout=10):
            raise ValueError("host session failed")
    with output.open("xb") as dest:
        dest.write(data)
    return dict(lock=state["lockSha256"], handle=handle, read=receipt, output=str(output))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("host", "root", "original", "output"):
        p.add_argument(name, type=Path)
    print(json.dumps(export(**vars(p.parse_args())), indent=2))
