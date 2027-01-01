"""Author loopback example. Two real bridge processes, private pipes, no game files."""
from contextlib import contextmanager
import json
from pathlib import Path
import subprocess
import sys


@contextmanager
def session():
    with subprocess.Popen([sys.executable, "-B", "-m", "tools.mods.network", "--enable-network"],
                          cwd=Path(__file__).resolve().parents[4], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as proc:
        def request(op, **data):
            proc.stdin.write(json.dumps(dict(op=op, **data)).encode() + b"\n")
            proc.stdin.flush()
            result = json.loads(proc.stdout.readline())
            if not result["ok"]:
                raise RuntimeError(result["error"])
            return result["data"]
        try:
            yield request
        finally:
            proc.stdin.close()


def main():
    with session() as host, session() as guest:
        room = host("host", name="云", capacity=2)
        guest("join", version=1, name="风", invite=room["invite"])
        scene = dict(phase="world", map="Q01", x=1, y=2, z=3, yaw=0)
        guest("state", view=scene)
        host("state", view=scene)
        guest("focus", active=True)
        guest("chat", text="你好")
        guest("focus", active=False)
        frame = host("poll")
        guest("state", view=dict(phase="story"))
        print(json.dumps(dict(peers=len(frame["members"]), visible=len(frame["ghosts"]),
                              messages=len(frame["chat"]), storyVisible=len(host("poll")["ghosts"]))))


if __name__ == "__main__":
    main()
