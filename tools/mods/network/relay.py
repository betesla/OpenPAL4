"""Explicit private-directory relay for an already player-authorized session.

Run only after the VK host has verified the active signed network capability.
Configuration and frame files are private player data; never log their contents.
"""
import argparse
import json
import os
from pathlib import Path
import time

from .__main__ import Bridge
from .room import Rejected, view


def atomic(path, obj):
    data = json.dumps(obj, ensure_ascii=False, allow_nan=False, separators=(",", ":"))
    temp = path.with_suffix(".tmp")
    with temp.open("w", encoding="utf-8", newline="\n") as stream:
        stream.write(data)
        stream.flush()
    # Windows denies replacement for the brief interval during which the
    # native reader owns a handle. This is not a network disconnection.
    for attempt in range(5):
        try:
            os.replace(temp, path)
            return
        except PermissionError:
            if attempt == 4:
                raise
            time.sleep(.005)


def serve(folder, allow_lan=False):
    folder = Path(folder).resolve(strict=True)
    if not folder.is_dir():
        raise ValueError("private session directory required")
    config = json.loads((folder / "relay-config.json").read_text(encoding="utf-8"))
    nonce = config["nonce"]
    if not isinstance(nonce, str) or not 16 <= len(nonce) <= 128:
        raise ValueError("invalid session nonce")
    start = config["start"]
    if start.get("op") not in ("host", "join"):
        raise ValueError("explicit host or join required")
    bridge = Bridge(True, allow_lan)
    sequence = last = 0
    current = {"phase":"hidden"}
    messages=[]
    last_chat=0.0
    updated = 0.0
    try:
        status = bridge.command(start)
        # Invite is intentionally stored only in this private directory.
        atomic(folder / "relay-status.json", status)
        while (folder / "relay-config.json").is_file():
            now = time.monotonic()
            try:
                path = folder / "vk-state.json"
                try:
                    with path.open("rb") as stream:
                        packet = stream.read(8193)
                    if len(packet) > 8192:
                        raise ValueError("oversize")
                    state = json.loads(packet)
                except FileNotFoundError:
                    # During startup or a local publication gap keep the last
                    # sample only until the same two-second liveness deadline.
                    state = {"nonce": None}
                if state["nonce"] == nonce and type(state["sequence"]) is int and state["sequence"] > last:
                    current = view(state["view"])
                    bridge.command({"op": "state", "view": current})
                    last, updated = state["sequence"], now
                if now - updated > 2:
                    bridge.command({"op": "state", "view": {"phase": "hidden"}})
                pending=folder/"vk-chat.json"
                if pending.is_file():
                    try:
                        if pending.stat().st_size<=1024:
                            line=json.loads(pending.read_bytes())
                            if line["nonce"]==nonce and current.get("phase")=="world" and now-updated<2:
                                bridge.command({"op":"focus","active":True})
                                try:
                                    bridge.command({"op":"chat","text":line["text"]})
                                finally:
                                    bridge.command({"op":"focus","active":False})
                    finally:
                        pending.unlink(missing_ok=True)
                result = bridge.command({"op": "poll"})
                if result["chat"]:
                    messages=result["chat"]
                    last_chat=now
                sequence += 1
                atomic(folder / "vk-frame.json", dict(nonce=nonce, sequence=sequence, connected=True,
                       members=result["members"], ghosts=result["ghosts"], chat=messages if now-last_chat<2 else []))
            except (OSError, ValueError, KeyError, TypeError, Rejected):
                # Never keep displaying a previously received position on failure.
                sequence += 1
                atomic(folder / "vk-frame.json", dict(nonce=nonce, sequence=sequence, connected=False,
                       members=[], ghosts=[], chat=[]))
            time.sleep(.2)
    finally:
        bridge.close()
        sequence += 1
        atomic(folder / "vk-frame.json", dict(nonce=nonce, sequence=sequence, connected=False,
               members=[], ghosts=[], chat=[]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--session-dir", required=True)
    parser.add_argument("--allow-lan", action="store_true")
    args = parser.parse_args()
    serve(args.session_dir, args.allow_lan)


if __name__ == "__main__":
    main()
