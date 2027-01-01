"""Fetch the fixed C/C++ dependencies into a private build directory."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tarfile
from urllib.request import urlopen

HERE = Path(__file__).resolve().parent
DEPS = [
    ("json.hpp", "https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp",
     "aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63"),
    ("mono.tar.gz", "https://codeload.github.com/LoupVaillant/Monocypher/tar.gz/refs/tags/4.0.2",
     "bc1ca30b1b2654e4e7daf2492c0d204200e55137f23fda6b7142fd7d523bd6b4"),
]


def prepare(root):
    root.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, "-B", HERE.parent / "mod_s0/runtime/prepare.py", root], check=True)
    for name, url, expected in DEPS:
        path = root / name
        if path.exists():
            data = path.read_bytes()
        else:
            with urlopen(url, timeout=60) as response:
                data = response.read()
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError(f"digest mismatch: {name}")
        if not path.exists():
            path.write_bytes(data)
        if name == "json.hpp":
            (root / "nlohmann").mkdir(exist_ok=True)
            (root / "nlohmann/json.hpp").write_bytes(data)
        else:
            with tarfile.open(path) as source:
                source.extractall(root, members=[x for x in source if x.isfile() and (
                    x.name.startswith("Monocypher-4.0.2/src/") or x.name.endswith("/LICENCE.md"))],
                    filter="data")
        print("Verified", name, expected)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]))
