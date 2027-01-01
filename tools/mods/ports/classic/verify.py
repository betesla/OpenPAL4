"""Exercise the signed extensions with the real PAL4 MOD CLI (no game window)."""
import argparse
import json
from pathlib import Path
import subprocess

from xuliang import HERE, KEY, MOD, call_operand, patch, sha


def require(condition, reason):
    if not condition:
        raise RuntimeError(str(reason))


def verify(host, root, original):
    expected, anchor = patch(original)
    for candidate in (original[:-1], expected, original[:-1]+bytes([original[-1]^1])):
        try:
            patch(candidate)
        except ValueError:
            continue
        raise RuntimeError("non-baseline member accepted")
    try:
        call_operand(expected, 2573)
    except ValueError:
        pass
    else:
        raise RuntimeError("already corrected operand accepted")

    voice = "classic.voice"
    hook, = json.loads((HERE/"dialogue/mod.json").read_bytes())["hooks"]
    site = json.loads(subprocess.check_output([host, "engine-describe", hook["target"]]))["data"]
    require(site["fingerprint"] == hook["fingerprint"] and site["channel"] == "frame", site)
    with subprocess.Popen([host, "session", root/"library", root/"trust.json"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as cli:
        def send(op, failure=None, **parameters):
            cli.stdin.write(json.dumps(dict(op=op, **parameters)).encode()+b"\n")
            cli.stdin.flush()
            response = json.loads(cli.stdout.readline())
            if failure:
                require(not response["ok"] and response["error"]["code"] == failure, response)
                return None
            require(response["ok"], response)
            return response["data"]

        require(json.loads(cli.stdout.readline())["data"]["protocol"] == 1, "unexpected protocol")
        profile = dict(base="pal4.base", enabled=[MOD, voice], settings={voice:dict(percent=80)})
        activation = send("activate", request="classic", profile=profile)
        lock = activation["lock"]
        require(lock["resources"][KEY] == MOD and hook["target"] in lock["hooks"], "wrong binding")
        require(activation["loaded"][voice]["result"] == 80, "voice setting ignored")
        handle = send("resource", key=KEY)
        require(handle["source"] == MOD, handle)
        data = send("read", handle=handle)
        require(data == {"bytes":len(expected), "sha256":sha(expected)}, data)

        def level():
            return send("service.call", owner=voice, api=voice, handler="level", value=0)["result"]

        levels = [level()]
        for delta, target in [(-5,75), (5,80), (-99,0), (125,100), (0,80)]:
            actual = send("ui.action", owner=voice, handler="adjust", value=delta)["result"]
            require(actual == target == level(), (actual, target))
            levels.append(actual)
        # CLI cannot impersonate the native SoundServices frame.
        send("engine.call", "hook.frame", key=hook["target"], value=0)
        send("stop")
        bare = send("activate", request="without-classic", profile=dict(base="pal4.base", enabled=[]))
        require(hook["target"] not in bare["lock"]["hooks"], "dangling hook")
        send("resource", "resource.missing", key=KEY)
        send("read", "handle.stale", handle=handle)
        send("service.call", "service.unavailable", owner=voice, api=voice, handler="level", value=0)
        send("stop")
        cli.stdin.close()
        require(cli.wait(timeout=10) == 0, "session failed")
    return dict(anchor=anchor, verifiedMember=data, voiceLevels=levels,
                expiredHandleRejected=True, removed=True, lock=activation["lockSha256"],
                nativeFrameExecuted=False, gameRun=False)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("host", "root", "csb"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    print(json.dumps(verify(args.host, args.root, args.csb.read_bytes()), indent=2))
