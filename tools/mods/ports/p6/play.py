"""Exercise the private Android saves on the desktop with the same signed profile."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from unittest.mock import patch

tools = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(tools / "dev"), str(tools / "combat")]
from player import Player, atomic
from evidence import snapshot


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def play(a):
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    source = a.assets / f"{a.slot}.dat"
    before = sha(source)
    receipt = json.loads((a.live / "apply.json").read_bytes())
    game = Player(out, a.exe, a.data, source, inspection=True)
    launch = subprocess.Popen

    def configure(argv, **kw):
        kw["env"]["PAL4_MOD_PREVIEW_NATIVE_CAMERA"] = "1"
        if a.banquet:
            clicks = [["choice", i] for i in (0, 1, 0, 2, 0, 7, 0)]
            kw["env"]["PAL4_TEST_SCENE_INPUT"] = json.dumps(dict(key="scene/banquet", clicks=clicks))
            kw["env"]["SDL_AUDIODRIVER"] = "dummy"
            argv = list(argv)
            i = argv.index("--audio-backend")
            del argv[i:i+2]
        return launch(argv, **kw)

    try:
        with patch.object(subprocess, "Popen", configure):
            state = game.start(dict(root=str(a.live), digest=receipt["lockSha256"]))
        shots = []
        for frame in (15, 45, 105, 180):
            if frame > state["frame"]:
                state = game.send("resume", frames=frame-state["frame"])
            image = snapshot(game, state, out / f"scene{frame}.png")
            shots.append(dict(image=image, scene=state["scene"]))
        game.verify_inputs()
        trace = (game.root / "logs/runtime.log").read_text("utf8", errors="replace")
        for line in trace.splitlines():
            if any(k in line for k in ("save loaded slot=", "venue notice", "venue commit", "stage rejected",
                                       "stage audio started", "stage exit", "fallback", "failed:", "fatal=")):
                print(line[:200])
        atomic(out / "proof.json", dict(display=game.check_display(), shots=shots, source=before))
        if before != sha(source) or "save loaded slot=0" not in trace:
            raise ValueError("invalid private checkpoint")
        if a.banquet and ("stage audio started" not in trace or "venue commit owner=local.feast" not in trace
                          or "stage rejected" in trace):
            raise ValueError("missing paid show")
        print(a.slot, state["scene"]["world"], state["scene"]["name"], state["frame"])
    finally:
        game.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("out", "assets", "live", "exe", "data"):
        parser.add_argument("--" + name, required=True, type=Path)
    parser.add_argument("--slot", type=int, choices=range(10, 15), required=True)
    parser.add_argument("--banquet", action="store_true")
    play(parser.parse_args())
