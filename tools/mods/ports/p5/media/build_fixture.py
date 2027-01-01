"""Build a local signed VFS dialogue fixture from a user-provided MP3; no media is bundled."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys


def main():
    p = argparse.ArgumentParser()
    for name in ("voice", "output", "key", "host"):
        p.add_argument("--" + name, type=Path, required=True)
    p.add_argument("--id", default="p5_voice")
    p.add_argument("--scene-name", default="test")
    a = p.parse_args()
    for name in (a.id, a.scene_name):
        if not re.fullmatch(r"[a-z0-9_-]+", name):
            raise ValueError("invalid voice or scene name")
    voice = a.voice.resolve(strict=True)
    if voice.suffix.lower() != ".mp3" or not 0 < voice.stat().st_size <= 32 << 20:
        raise ValueError("provide a nonempty MP3 up to 32 MiB")
    out = a.output.resolve()
    if out.is_relative_to(Path(__file__).resolve().parents[4]):
        raise ValueError("use a private output directory outside the worktree")
    out.mkdir(parents=True, exist_ok=False)
    project = out / "project"
    (project / "content").mkdir(parents=True)
    shutil.copyfile(voice, project / "content/voice.mp3")
    manifest = {
        "format": 1, "id": "local.p5voice", "role": "extension", "version": "1.0.0",
        "hostApi": "^1.0.0",
        "resources": {
            f"vfs/palsound/{a.id}.mp3": "content/voice.mp3",
            f"vfs/scene-audio/local.p5voice/{a.scene_name}.mp3": "content/voice.mp3",
        },
    }
    (project / "mod.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf8")
    tool = Path(__file__).resolve().parents[3] / "build.py"
    subprocess.run([sys.executable, "-B", tool, project, out / "local.p5voice.p4mod",
                    "--key", a.key, "--host", a.host], check=True)
    with voice.open("rb") as source:
        proof = {"id": a.id, "sha256": hashlib.file_digest(source, "sha256").hexdigest()}
    (out / "source.json").write_text(json.dumps(proof, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
