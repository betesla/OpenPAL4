"""Drive a real session exclusively over standard MCP stdio. No game/test API shortcuts."""
import argparse
import asyncio
import ctypes
import json
import math
import os
from pathlib import Path
import sys
import time
import uuid

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

from protocol import METHODS, WRITES

POWER = "demo.power/src/power.ts"
MANIFEST = "demo.power/mod.json"


def check(ok, info):
    if not ok:
        raise AssertionError(info)


class Agent:
    def __init__(self, mcp, output):
        self.mcp = mcp
        self.version = {}
        self.output = output
        self.log = []
        self.id = None

    async def call(self, name, fail=None, exact=None, **args):
        arguments = exact if exact is not None else {**(self.version if name in WRITES else {}), **args}
        start = time.time_ns()
        result = await self.mcp.call_tool(name, arguments)
        reply = result.structuredContent
        check(reply and json.loads(result.content[0].text) == reply, result.content[0].text[:300])
        self.log.append(dict(method=name, arguments=arguments, reply=reply, clientMs=(time.time_ns()-start)/1e6))
        with (self.output / "transcript.jsonl").open("a", encoding="utf-8") as stream:
            print(json.dumps(self.log[-1], ensure_ascii=False), file=stream)
        print(name, reply["runtimeGeneration"], reply.get("error",{}).get("code","ok"), flush=True)
        self.id = self.id or reply["sessionId"]
        check(self.id == reply["sessionId"] and reply["requestId"], reply)
        check(reply["ok"] == (fail is None) == (not result.isError), str(reply)[:650])
        if name in {"visual.inspect","visual.wait"} and not fail:
            import base64, hashlib
            image=result.content[1]
            check(image.type=="image" and image.mimeType=="image/png" and
                  hashlib.sha256(base64.b64decode(image.data,validate=True)).hexdigest()==reply["data"]["overlay"]["sha256"],
                  "MCP did not deliver the matching HUD overlay")
        if fail:
            check(reply["error"]["code"] == fail, reply["error"])
        self.version = dict(expectedRevision=reply["projectRevision"], expectedGeneration=reply["runtimeGeneration"])
        return reply.get("error",reply["data"])

    async def check_trace(self, amount):
        trace = await self.call("trace.explain")
        check([s["result"] for s in trace["chain"]] == [90,amount,100], trace)
        check(trace["limitedBy"]["handler"] == "demo.cap/limit" and
              trace["limitedBy"]["function"]["source"] == "src/cap.ts" and
              trace["damage"] == dict(main=-100,secondary=-22.5), trace)
        return trace

    async def change(self):
        text = (await self.call("project.read", path=MANIFEST))["text"]
        manifest = json.loads(text)
        check(manifest["settings"]["percent"]["default"] == 20, "use a new private session")
        manifest["settings"]["percent"]["default"] = 50
        candidate = await self.call("project.check", edits={MANIFEST:json.dumps(manifest, indent=2)+"\n"})
        check(not candidate["applied"] and not candidate["requiresRestart"] and
              set(candidate["reused"]) == {"pal4.base","demo.cap"}, candidate)
        return candidate

    async def waiting(self):
        start = await self.call("session.inspect")
        candidate = await self.change()
        paused = await self.call("visual.wait", when={"waiting":True})
        check(paused["scene"]["waiting"], paused)
        inspected = await self.call("visual.inspect")
        check(paused["frame"]==inspected["frame"] and paused["scene"]==inspected["scene"],
              "Inspection advanced the suspended script")
        error = await self.call("runtime.apply", fail="script.waiting", digest=candidate["digest"])
        old = await self.call("session.inspect")
        check(start["lock"] == old["lock"] and old["paused"], old)
        recovery = await self.call("runtime.restore")
        check(not recovery["engineRestarted"] and recovery["sceneRebuilt"], recovery)
        await self.check_trace(108)
        return dict(wait=paused, refusal=error, recovery=recovery)

    async def native(self, key, channel, phase, require_hit):
        start = await self.call("session.inspect")
        bridge = start["mode"]=="bridge"
        check(start["alive"] and (bridge or start["paused"]) and start["engineSdk"] and not start["dirty"], start)
        check(not (bridge and require_hit),"Only game mode executes instrumented engine functions")
        prior = self.version["expectedRevision"]
        check(start["activeRevision"]==prior, "Use a fresh private workspace matching the paused preview")
        matches = await self.call("sdk.search",query=key,platform="windows",channel=channel)
        check(any(row["id"]==key for row in matches["items"]),matches)
        decl = await self.call("sdk.types",id=key)
        check("Pal4Site_" + key in decl["declaration"],"missing SDK types")
        patch = await self.call("sdk.hook",id=key,channel=channel,phase=phase,package="demo.power")
        check(patch["hostVerified"] and not patch["warning"],"expected non-destructive hook")
        edits = patch["edits"]
        original = {path:(await self.call("project.read",path=path,raw=True))["text"] for path in edits}
        impacts = []
        if bridge:
            # Exercise a real transaction in both generations. A loaded native
            # hook is not a native hit when running without the game.
            impacts.append(await self.call("runtime.bridgeImpact"))
            check(impacts[0]["damage"]["main"]==-100,impacts)
            manifest = json.loads(edits[MANIFEST])
            manifest["settings"]["percent"]["default"] = 0
            edits[MANIFEST] = json.dumps(manifest,indent=2)+"\n"
        applied = await self.call("runtime.iterate",edits=edits)
        try:
            check(applied["verified"] and applied["pid"]==start["pid"] and not applied["engineRestarted"],applied)
            if bridge:
                impacts.append(await self.call("runtime.bridgeImpact"))
                check(impacts[1]["damage"]["main"]==-90 and impacts[1]["lock"]==applied["lock"],impacts)
            else:
                await self.call("runtime.step")
            live = (await self.call("sdk.inspect",id=key))["live"]
            target = patch["hook"]["target"]
            check(live["lock"]==applied["lock"] and target in live["hooks"] and not live["failures"],live)
            audit = await self.call("sdk.audit",id=key)
            check(audit["id"]==key and channel in audit["channels"] and
                  audit["live"]["lock"]==live["lock"] and not audit["live"]["failures"],audit)
            if require_hit:
                check(live["hits"].get(target,{}).get("count",0)>0,live)
                check(audit["live"]["hits"].get(target,{}).get("count",0)>0,audit)
            bad = await self.call("runtime.iterate",fail="build.failed",edits={POWER:edits[POWER]+"\nfunction broken( {"})
            check(bad["rollback"]=={"runtime":"unchanged","sources":"restored"},bad)
            check(self.version["expectedRevision"]==applied["activeRevision"],bad)
            check((await self.call("session.inspect"))["lock"]==applied["lock"],"failed iteration changed runtime")
        finally:
            # Never overwrite a developer edit that arrived during the probe.
            if self.version["expectedRevision"]==applied["activeRevision"]:
                restored = await self.call("runtime.iterate",edits=original)
                check(restored["lock"]==start["lock"] and self.version["expectedRevision"]==prior,restored)
                if bridge:
                    impacts.append(await self.call("runtime.bridgeImpact"))
                    check(impacts[-1]["damage"]["main"]==-100 and impacts[-1]["lock"]==start["lock"],impacts)
        return dict(applied=applied,live=live,audit=audit,rejected=bad,restored=restored,impacts=impacts)

    async def run(self, quick=False):
        start = await self.call("session.inspect")
        check(start["alive"] and start["scene"] == "M01/1" and start["paused"], start)
        view = await self.call("visual.inspect")
        check(view["frame"]==start["frame"] and view["scene"]==start["state"], "Mismatched paused scene")
        await self.call("session.select", path=POWER)
        reg = await self.call("registry.resolve", key="combat.physical")
        check(reg["providers"] == ["pal4.base"] and reg["lock"] == start["lock"], reg)
        point = await self.call("checkpoint.capture")
        event = dict(checkpointId=point["checkpointId"], event="combat.physical:2")
        trace20 = await self.check_trace(108)
        original = await self.call("replay.until", **event)
        prior = self.version.copy()
        candidate = await self.change()
        await self.check_trace(108)  # a checked digest alone cannot change the running code
        await self.call("runtime.apply", fail="revision.stale", digest=candidate["digest"], **prior)
        request = dict(requestId=uuid.uuid4().hex, digest=candidate["digest"], **self.version)
        applied = await self.call("runtime.apply", exact=request)
        check(applied == await self.call("runtime.apply", exact=request), "retry changed state")
        check(self.log[-1]["reply"] == self.log[-2]["reply"], "idempotent response changed")
        await self.call("runtime.apply", fail="request.conflict", exact=dict(request, digest="different"))
        await self.call("runtime.apply", fail="generation.stale", digest=candidate["digest"],
                        expectedGeneration=request["expectedGeneration"])
        trace50 = await self.check_trace(135)
        check(not applied["engineRestarted"] and not applied["executed"] and applied["pid"] == start["pid"], applied)
        await self.call("capture.diff", fail="diff.stale", before=original["runId"], after=original["runId"])
        updated = await self.call("replay.until", **event)
        check(original["pid"] == updated["pid"] == start["pid"] and updated["sceneRebuilt"] and
              updated["frame"] > original["frame"] and updated["generation"] == original["generation"] + 1,
              "not an in-process replay")
        diff = await self.call("capture.diff", before=original["runId"], after=updated["runId"])
        for run, percent in [(original,20),(updated,50)]:
            hit = run["impact"]
            chain = [s for s in hit["trace"] if s["target"].endswith("::physical.magnitude(f32)->f32")]
            value = chain[0]["result"]
            expected = min(100, ctypes.c_float(value * (100 + percent) / 100).value)
            hp = hit["settlement"]
            check(value != 90 and hit["damage"]["main"] == -expected and hit["damage"]["secondary"] == 0
                  and hp["hp_after"] == max(0,hp["hp_before"] - int(expected)) and hp["reflection"] == 0
                  and hp["sourceRole"] == 2501 and hp["targetRole"] == 1001 and len(hp["rng"]) == 9, hit)
            check(all(t > 0 for t in run["timingMs"].values()) and run["firstReplayOfBuild"], run["timingMs"])
        check(diff["sameInputs"] and diff["sameRandom"] and diff["settlement"]["hp_after"]["delta"] < 0, diff)
        replay = await self.call("trace.explain", runId=updated["runId"])
        check(replay["lock"] == applied["lock"] and not replay["limitedBy"], replay)
        report = dict(original=original, updated=updated, trace20=trace20, trace50=trace50, diff=diff)
        if quick:
            return report
        text = (await self.call("project.read", path=POWER))["text"]
        await self.call("project.draft", path=POWER, text=text + "// unsaved\n")
        conflict = await self.call("project.check", fail="draft.conflict", edits={POWER:text+"// external\n"})
        check("unsaved" in conflict["diff"] and "external" in conflict["diff"], conflict)
        read = await self.call("project.read", path=POWER)
        check(read["text"] == text and "unsaved" in read["draft"], read)
        await self.call("project.discard", path=POWER)
        error = await self.call("project.check", fail="build.failed", edits={POWER:text.replace(
            "return value *", 'return "type-error"; //')})
        check("2322" in str(error) or "assignable" in str(error), error)
        check((await self.call("session.inspect"))["lock"] == applied["lock"], "bad candidate replaced active")
        await self.check_trace(135)
        await self.call("runtime.apply", fail="candidate.stale", digest=applied["lock"])
        restored = await self.call("runtime.restore")
        check(not restored["engineRestarted"] and restored["sceneRebuilt"] and restored["lock"] == applied["lock"]
              and restored["checkpointId"] == point["checkpointId"], restored)
        check((await self.call("project.read", path=POWER))["text"] == text, "source restore mismatch")
        await self.call("capture.diff", fail="diff.stale", before=original["runId"], after=updated["runId"])
        at_rest = await self.call("runtime.pause")
        await asyncio.sleep(1.2)
        idle = await self.call("session.inspect")
        step = await self.call("runtime.step")
        resume = await self.call("runtime.resume", frames=5)
        check(idle["frame"] == at_rest["frame"] and step["steps"] == at_rest["steps"]+1 and
              step["frame"] == at_rest["frame"]+1 and resume["steps"] == step["steps"]+5 and
              math.isclose(resume["seconds"]-at_rest["seconds"], .017*6, abs_tol=.00001), (idle,step,resume))
        await self.check_trace(135)
        report.update(error=error, recovery=restored, pause=at_rest, step=step, resume=resume)
        return report


async def main(options):
    options.output.mkdir(parents=True, exist_ok=False)
    program = Path(__file__).with_name("protocol.py")
    server = StdioServerParameters(command=sys.executable,
        args=["-B",str(program),"--session",str(options.session),"mcp"], env=dict(os.environ))
    async with stdio_client(server) as (read,write):
        async with ClientSession(read,write) as client:
            await client.initialize()
            check({t.name for t in (await client.list_tools()).tools} == set(METHODS), "tool list incomplete")
            agent = Agent(client, options.output)
            if options.native:
                result = await agent.native(options.native,options.channel,options.phase,options.require_hit)
            else:
                result = await (agent.waiting() if options.story else agent.run(options.quick))
            (options.output / "result.json").write_text(json.dumps(result,indent=2),encoding="utf-8")
            print("PASS", options.output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--session", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--quick", action="store_true")
    parser.add_argument("--story", action="store_true")
    parser.add_argument("--native", help="Exercise sdk.* and runtime.iterate over MCP with this function ID")
    parser.add_argument("--channel", default="frame")
    parser.add_argument("--phase", default="")
    parser.add_argument("--require-hit", action="store_true", help="Require a real native call during runtime.step")
    asyncio.run(main(parser.parse_args()))
