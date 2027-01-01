"""Fail closed when an isolated native surface belongs to different sources."""
import hashlib
import json
from pathlib import Path
import sys


def check(out, game):
    for base, index in ((out, "outputs.json"), (game, "inputs.json")):
        records = json.loads((out/index).read_bytes())
        for name, target in records.items():
            path = base/name
            if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != target:
                raise ValueError(f"Stale native surface: {name}. Regenerate using native_surface.py "
                                 "--selection <surface>/selection.json --out <surface> and retry.")


if __name__ == "__main__":
    check(Path(sys.argv[1]), Path(__file__).resolve().parents[3]/"game")
