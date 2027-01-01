"""Serial S3 acceptance suite: SDK client, editor automation, crash and latency evidence."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import sys
import time

from player import HERE, atomic, displays
from protocol import Channel
from session import Session


def check(value, message):
    if not value:
        raise AssertionError(message)


def editor_test(folder, editor):
    private = folder / "editor"
    private.mkdir()
    env = dict(os.environ, PAL4_MOD_SESSION=str(folder), PAL4_TEST_DISPLAY="1")
    select = dict(method="session.select",requestId="cross-proof",params=dict(path="demo.power/src/power.ts"))
    atomic(private / "commands.json", [{"method":"session.inspect"},select])
    probe = subprocess.run([editor / "pal4_vk_session_probe.exe", private / "commands.json"],
                           check=True, env=env, stdout=subprocess.PIPE, cwd=private, timeout=60)
    receipt = json.loads(probe.stdout)
    atomic(private / "probe.json", receipt)
    for mode, actions in [
            ("semantic",[dict(id="s",command="vk.request",args=select)]),
            ("gui",[dict(id="ready",command="gui.vk_wait"),
                    dict(id="select",command="gui.click",args={"id":"vk.select.power"}),
                    dict(id="done",command="gui.vk_wait")])]:
        request, result = (private / (mode + suffix) for suffix in (".json","-out.json"))
        atomic(request, dict(schema="pal4-editor-automation/v2", request_id=mode, mode=mode, actions=actions,
                             observe=["vk","app"]))
        atomic(private / (mode + "-monitors.json"), displays())
        subprocess.run([editor / "pal4_editor.exe","--automation-no-scene",f"--automation={request}",
                        f"--automation-out={result}",f"--user-settings={private / 'settings.json'}"],
                       check=True, env=env, cwd=private, timeout=60)
        reply = json.loads(result.read_bytes())
        state = reply["snapshot"]["vk"]
        check(state["inspectorGuid"] and state["inspectorGuid"] == state["selected"]["guid"]
              and state["editorPath"] == select["params"]["path"], state)
        if mode == "semantic":
            check(reply["actions"][0]["response"] == receipt["results"][-1], "GUI/CLI receipts diverged")


def crash_test(session):
    client = Channel(session.root)
    start = client.send("session.inspect", {})
    info = start["data"]
    old = dict(expectedRevision=start["projectRevision"], expectedGeneration=start["runtimeGeneration"])
    # Kill only our own private child's process handle. Never find a game by name or PID.
    session.player.process.kill()
    session.player.process.wait(10)
    dead = client.send("session.inspect", {})
    check(not dead["data"]["alive"] and dead["data"]["frame"] is None and
          dead["data"]["diagnostic"]["cause"]["code"] == "TS_DIAGNOSTIC", dead)
    failed = client.send("replay.until",dict(**old,checkpointId=info["checkpointId"],event="combat.physical:2"))
    check(failed["error"]["code"] == "player.exited", failed)
    restored = client.send("runtime.restore", old)
    check(restored["ok"] and restored["data"]["engineRestarted"] and restored["data"]["lock"] == info["lock"]
          and restored["runtimeGeneration"] > start["runtimeGeneration"], restored)
    stale = client.send("runtime.step",old)
    check(stale["error"]["code"] == "generation.stale", stale)
    probe = client.send("trace.explain", {})
    check(probe["data"]["limitedBy"]["input"] == 135, probe)
    atomic(session.root / "crash.json", dict(before=start,dead=dead,rejected=failed,restore=restored,
                                            stale=stale,probe=probe))


def one(options, name, story=False, quick=False, native=None):
    options.session = folder = options.output / name
    options.story = story
    session = Session(options)
    with ThreadPoolExecutor(max_workers=1) as executor:
        future = executor.submit(session.serve)
        try:
            deadline = time.monotonic()+150
            while not (folder / "session.json").exists():
                if future.done():
                    future.result()
                check(time.monotonic() < deadline, "session startup timeout")
                time.sleep(.05)
            command = [sys.executable,"-B",HERE / "acceptance.py","--session",folder,"--output",folder / "agent"]
            if story:
                command.append("--story")
            if quick:
                command.append("--quick")
            if native:
                command.extend(["--native",native,"--phase","before","--require-hit"])
            subprocess.run(command, check=True, timeout=480)
            if not story and not quick and not native:
                crash_test(session)
                editor_test(folder, options.editor.resolve())
        finally:
            (folder / "stop").touch()
            future.result(timeout=170)
    return json.loads((folder / "agent/result.json").read_bytes())


def distribution(values):
    ordered = sorted(values)
    return dict(n=len(values), median=statistics.median(values), p95=ordered[math.ceil(.95*len(values))-1],
                min=ordered[0], max=ordered[-1], samples=values)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("output","exe","data","slot","host","clang","key","editor"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--rounds",type=int,default=3)
    parser.add_argument("--surface",type=Path)
    parser.add_argument("--native",help="Require a signed same-process native frame hit over MCP")
    options = parser.parse_args()
    options.visible, options.workspace = False, None
    options.output = options.output.resolve()
    options.output.mkdir(parents=True,exist_ok=False)
    check(options.rounds >= 1, "need at least one field run")
    if options.native:
        check(options.surface,"--native needs the SDK for this build")
        one(options,"native",native=options.native)
    runs = [one(options, "field-%02d" % i, quick=i>1) for i in range(1,options.rounds+1)]
    one(options, "story", story=True)
    stats = {}
    for name in ("original","updated"):
        samples = [r[name] for r in runs]
        mode = samples[0]["cache"]
        check(all(r["cache"] == mode for r in samples), "cache mode changed")
        stats[mode] = {k:distribution([r["timingMs"][k] for r in samples]) for k in samples[0]["timingMs"]}
    atomic(options.output / "timing-ms.json", stats)
    print("PASS VK S3", options.output)


if __name__ == "__main__":
    main()
