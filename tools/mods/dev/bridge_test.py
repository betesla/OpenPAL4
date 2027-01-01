"""Exercise the actual S3 host ABI with an isolated copy of S2 signed fixtures."""
import argparse
import ctypes as c
import json
from pathlib import Path
import shutil
import tempfile


def check(value, reason):
    if not value:
        raise AssertionError(reason)


def snapshot():
    roll = dict(lower=1, upper=1, sample=4000000999)
    element = dict(stat=0, bonus=0, scaling=1, attacker_element=0,
                   defender_element=0, roll=roll, actor_factor=1)
    return dict(attack_stat=90, scaling=1, defense_stat=0, roll=roll,
                actor_factor=1, target_factor=1, secondary_factor=0.25,
                reduction=0, apply_half=False, half=1, bonus=0, elements=[element] * 5)


class Bridge:
    def __init__(self, host, root, log):
        self.entry = c.CDLL(str(host.resolve())).pal4_combat_v1
        self.entry.argtypes = [c.POINTER(c.c_void_p), c.c_char_p, c.c_char_p,
                               c.POINTER(c.c_float), c.POINTER(c.c_float),
                               c.POINTER(c.c_char), c.c_size_t]
        self.entry.restype = c.c_int
        self.session = c.c_void_p()
        options = dict(root=str(root), log=str(log))
        if (root / "steps.json").is_file():
            options["steps"] = str(root / "steps.json")
        self.call("open", options)

    def call(self, op, payload=None):
        main, secondary = c.c_float(), c.c_float()
        data = json.dumps(payload, separators=(",", ":")).encode()

        def invoke(command, size):
            buf = c.create_string_buffer(size)
            rc = self.entry(c.byref(self.session), command.encode(), data,
                            c.byref(main), c.byref(secondary), buf, size)
            return rc, buf.value

        # Force the cached response path, including for non-idempotent commands.
        rc, result = invoke(op, 64 if op == "dev" else 4096)
        if rc == 2:
            check(op == "dev", (op, result))
            rc, result = invoke("dev.read", int(result))
        check(rc == 0, (op, result))
        return json.loads(result) if op == "dev" else (main.value, secondary.value)

    def dev(self, op, **kwargs):
        return self.call("dev", dict(op=op, **kwargs))


def exercise(bridge, root, update):
    call, dev = bridge.call, bridge.dev
    initial = dev("status")
    check(initial["generation"] == 1 and initial["loaded"] and initial["lock"], initial)
    request = dict(root=str(update), id="power20", expectedGeneration=1)
    data = snapshot()
    # Disk drift must not affect a fork or force rediscovery until explicit apply.
    shutil.rmtree(root / "library")
    first = dev("beginReplay", runId="first")
    check(first["generation"] == 1 and first["replay"] and first["hits"] == 0, first)
    call("begin")
    check(dev("apply", **request)["error"]["code"] == "action.busy", "apply while pinned")
    check(dev("beginReplay", runId="bad")["error"]["code"] == "action.busy", "reset while pinned")
    state = dev("progress")
    probe = dev("probe", input=data)
    check(state["pinned"] and dev("progress") == state, "probe changed action state")
    check(probe["lock"] == initial["lockSha256"] and probe["damage"]["main"] == -90, probe)
    check(call("evaluate", data) == (-90, -22.5), "generation one")
    call("commit")
    changed = dev("apply", **request)
    check(changed["generation"] == 2 and changed["lockSha256"] != initial["lockSha256"], changed)
    check(changed["runId"] == "first" and changed["hits"] == 1, changed)
    check(dev("apply", **request)["error"]["code"] == "generation.stale", "stale update")
    (update / "trust.json").write_text("{}", encoding="utf-8")
    failure = dev("apply", root=str(update), id="bad", expectedGeneration=2)
    check(failure["error"]["code"] and dev("status") == changed, failure)
    probe = dev("probe", input=data)
    check(probe["generation"] == 2 and probe["lock"] == changed["lockSha256"] and
          probe["damage"]["main"] == -108 and probe["trace"], probe)
    call("begin")
    check(call("evaluate", data) == (-108, -22.5), "new generation in same replay")
    call("commit")
    check(dev("progress") == dict(generation=2, hits=2, action=2, pinned=False, runId="first"),
          "replay counters")
    second = dev("beginReplay", runId="second")
    check(second["hits"] == second["action"] == 0 and second["generation"] == 2, second)
    call("begin")
    check(call("evaluate", data) == (-108, -22.5), "fresh replay")
    call("commit")
    check(not dev("endReplay")["replay"], "endReplay")
    check(call("evaluate", data) == (-108, -22.5), "live VM")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", type=Path, required=True, help="pal4_combat_host shared library")
    parser.add_argument("--root", type=Path, required=True, help="output of combat/prepare.py")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp).resolve()
        root, update, log = base / "initial", base / "new", base / "hits.jsonl"
        for path in (root, update):
            shutil.copytree(args.root / "library", path / "library")
            for name in ("profile.json", "trust.json", "steps.json"):
                shutil.copyfile(args.root / name, path / name)
        (update / "profile.json").write_text(json.dumps({
            "base": "pal4.base", "enabled": ["demo.power"],
            "settings": {"demo.power": {"percent": 20}}}), encoding="utf-8")
        bridge = Bridge(args.host, root, log)
        try:
            exercise(bridge, root, update)
        finally:
            bridge.call("close")
        rows = [json.loads(line) for line in log.read_bytes().splitlines()]
        hits = [(r["runId"], r["action"], r["generation"], r["damage"]["main"])
                for r in rows if r["event"] == "hit"]
        check(hits == [("first", 1, 1, -90), ("first", 2, 2, -108), ("second", 1, 2, -108)], hits)
        check(sum(r["event"] == "accepted" for r in rows) == 1, "duplicate apply")
        print("S3 bridge: pinned update rejection, isolated forks, hot switch and run IDs passed")


if __name__ == "__main__":
    main()
