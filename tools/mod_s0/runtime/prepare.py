"""Fetch only the two pinned S0 host dependencies; never used by the player."""
import argparse
import hashlib
from pathlib import Path
import tarfile
import urllib.request

SOURCES = [
    ("quickjs.tar.xz", "https://bellard.org/quickjs/quickjs-2025-09-13-2.tar.xz",
     "996c6b5018fc955ad4d06426d0e9cb713685a00c825aa5c0418bd53f7df8b0b4"),
    ("wasm3.tar.gz", "https://codeload.github.com/wasm3/wasm3/tar.gz/refs/tags/v0.5.0",
     "b778dd72ee2251f4fe9e2666ee3fe1c26f06f517c3ffce572416db067546536c"),
]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("deps", type=Path)
    args = parser.parse_args()
    args.deps.mkdir(exist_ok=True, parents=True)
    for name, url, expected in SOURCES:
        archive = args.deps / name
        if not archive.exists():
            with urllib.request.urlopen(url, timeout=45) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != expected:
                raise ValueError(f"digest mismatch: {url}")
            archive.write_bytes(data)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != expected:
            raise ValueError(f"digest mismatch: {archive}")
        with tarfile.open(archive) as tf:
            # The upstream wasm3 platform examples include symlinks that
            # need elevated privileges to unpack on some Windows machines.
            # This lab uses only the top-level files and the core sources.
            files = [entry for entry in tf if entry.isfile()
                     and (entry.name.count("/") == 1 or entry.name.startswith("wasm3-0.5.0/source/"))]
            tf.extractall(args.deps, members=files, filter="data")
        print("Verified", expected, name)


if __name__ == "__main__":
    main()
