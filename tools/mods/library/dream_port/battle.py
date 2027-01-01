"""Reproducibly upgrade only the first-person battle reducer, never author inputs."""
from hashlib import sha256
from pathlib import Path


def upgrade_battle(source: str) -> str:
    begin = "function fight(x:any,s:any):any{"
    end = "function director(x:any):any{"
    if source.count(begin) != 1 or source.count(end) != 1:
        raise ValueError("unexpected battle reducer boundaries")
    first, last = source.index(begin), source.index(end)
    digest = sha256(source[first:last].replace("\r\n","\n").encode("utf8")).hexdigest()
    if first >= last or digest != "9e6154ba9c87456200665716b851a4c457cd025a3bd4e8606008106a0b5def93":
        raise ValueError("unrecognized legacy battle reducer")
    policy = Path(__file__).with_name("battle.ts").read_text(encoding="utf-8")
    return source[:first] + policy.rstrip() + "\n" + source[last:]
