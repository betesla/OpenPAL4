"""Resume copying content-addressed data into an isolated debug application's private store."""
import argparse
import hashlib
import io
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import time
import uuid


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("adb")
    p.add_argument("device")
    p.add_argument("app")
    p.add_argument("store", type=Path)
    a = p.parse_args()
    if not re.fullmatch(r"org\.pal4\.port\.vkmods\.[a-z][a-z0-9_]*", a.app):
        p.error("use a separate VK test package")
    files = {x.name: x for x in a.store.iterdir() if x.is_file()}
    for name, f in files.items():
        if not re.fullmatch("[0-9a-f]{64}", name) or hashlib.sha256(f.read_bytes()).hexdigest() != name:
            raise ValueError(name)
    if not files:
        p.error("no blocks")

    def run(command, payload=b"", timeout=120):
        return subprocess.run([a.adb, "-s", a.device, "shell", "-T", command], input=payload,
                              timeout=timeout, capture_output=True, check=True).stdout.decode()

    def inside(command):
        return f"run-as {a.app} sh -c 'mkdir -p files/mods/store && cd files/mods/store && {command}'"

    remote = "/data/local/tmp/" + a.app + "." + uuid.uuid4().hex + ".tar"
    for attempt in range(60):
        try:
            run("input keyevent KEYCODE_WAKEUP", timeout=12)
            rows = run(inside("if ls | grep -q .; then sha256sum *; fi; echo done"))
            if not rows.rstrip().endswith("done"):
                raise IOError("incomplete inventory")
            valid = {v[1] for row in rows.splitlines() if len(v := row.split()) == 2 and v[0] == v[1]}
            todo = sorted(set(files) - valid, key=lambda k: files[k].stat().st_size)
            print(f"{len(files)-len(todo)}/{len(files)} verified; {sum(files[k].stat().st_size for k in todo)} bytes left", flush=True)
            if not todo:
                return
            while todo:
                buf = io.BytesIO()
                with tarfile.open(mode="w", fileobj=buf, format=tarfile.USTAR_FORMAT) as tar:
                    while todo and buf.tell() < 20 << 20:
                        name = todo.pop()
                        info = tarfile.TarInfo(name)
                        info.size, info.mode = files[name].stat().st_size, 0o600
                        with files[name].open("rb") as src:
                            tar.addfile(info, src)
                # Windows adb shell treats 0x1a as EOF for non-console stdin.
                # Use the binary sync protocol, then extract as the app UID.
                with tempfile.TemporaryDirectory() as directory:
                    source = Path(directory) / "part.tar"
                    source.write_bytes(buf.getvalue())
                    subprocess.run([a.adb, "-s", a.device, "push", str(source), remote],
                                   timeout=150, capture_output=True, check=True)
                    run(inside("tar -xf -") + " < " + remote + " && rm " + remote)
                print("remaining:", len(todo), flush=True)
        except (OSError, subprocess.SubprocessError) as exc:
            print(str(exc), getattr(exc, "stderr", b""), flush=True)
            if attempt % 4 == 3 and re.fullmatch(r"[0-9.]+:[0-9]+", a.device):
                try:
                    subprocess.run([a.adb, "connect", a.device], timeout=20)
                except subprocess.TimeoutExpired:
                    pass
            time.sleep(3)
    raise SystemExit("transfer incomplete")


if __name__ == "__main__":
    main()
