"""The editor, MCP adapter and CLI all submit the same session envelopes."""
import argparse
import json
import os
from pathlib import Path
import re
import sys
import time
import uuid

METHODS = {
    "session.inspect": ("Inspect VK process, selected asset, revision, active lock, checkpoint and drafts. If repair is present, follow repair.next before runtime calls.", {}),
    "session.select": ("Select an asset by project-relative path, GUID or ID.", {"path":"string","guid":"string","id":"string"}),
    "project.read": ("Read disk text and optional editor draft; raw keeps original line endings.",
                     {"path!":"string","raw":"boolean"}),
    "project.draft": ("Stage an unsaved editor buffer.", {"path!":"string","text!":"string"}),
    "project.discard": ("Discard a particular draft.", {"path!":"string"}),
    "registry.resolve": ("Resolve the loaded combat.physical interface or exact function key.", {"key":"string"}),
    "sdk.search": ("Search the selected engine surface by signature, source, owner or ID; kind=type searches objects.",
                   {"query":"string","kind":"string","channel":"string","platform":"string",
                    "offset":"integer","limit":"integer"}),
    "sdk.inspect": ("Read full native function or object metadata by ID.", {"id!":"string"}),
    "sdk.audit": ("Audit semantic restrictions, observed compiler platforms and supported channels by stable ID.", {"id!":"string"}),
    "sdk.types": ("Generate scoped TypeScript declarations for a native site or object.", {"id!":"string"}),
    "sdk.hook": ("Verify a native fingerprint with the host and propose TS/Wasm hook text; optional package returns edits, not a write.",
                 {"id!":"string","channel":"string","handler":"string","phase":"string",
                  "language":"string","package":"string"}),
    "trace.explain": ("Explain a resource, event or provider by key; otherwise inspect a combat trace.", {"runId":"string","key":"string"}),
    "checkpoint.capture": ("Capture at the stable M01 test-slot boundary.", {}),
    "project.check": ("Save complete UTF-8 texts by relative path and check a signed candidate. Does not activate it.",
                      {"edits":"object","saveDraft":"boolean"}),
    "capabilities.inspect": ("Read the actual host contract table, including budgets and lifetimes.", {}),
    "trace.inspect": ("Read actual event, service and write history. Filter by owner, key or cursor.", {"owner":"string","key":"string","after":"integer","generation":"integer"}),
    "capabilities.audit": ("Compare author contracts with the live host and profile.", {}),
    "scope.inspect": ("Inspect current listeners, live generation, pending tickets and scope IDs.", {}),
    "reload.plan": ("Preflight a checked candidate on a disposable runtime fork.", {"digest!":"string"}),
    "reload.apply": ("Preflight, then switch the verified candidate at the action boundary.", {"digest!":"string"}),
    "runtime.apply": ("Activate a checked digest between actions. Does not demonstrate execution.", {"digest!":"string"}),
    "runtime.start": ("Only during initial build repair: start the first private preview from the latest project.check digest. Not a hot reload or gameplay test.", {"digest!":"string"}),
    "runtime.crosscheck": ("Apply signed edits on the paused desktop and verify the exact lock via two private field replays. Requires startup lab opt-in; replaces the marked lab profile. Failures trigger rollback.",
                           {"edits":"object","saveDraft":"boolean"}),
    "runtime.iterate": ("Build signed edits, preflight and hot-apply on the paused VK process. Verify the live lock or roll back.",
                        {"edits":"object","saveDraft":"boolean"}),
    "runtime.bridgeImpact": ("Headless only: commit one fixed physical input on the active host ABI, not a VM fork.", {}),
    "replay.until": ("Replay the checkpoint until combat.physical:1 or combat.physical:2, with fresh evidence.",
                     {"checkpointId!":"string","event!":"string"}),
    "capture.diff": ("Compare a historical run to the current paused run.", {"before!":"string","after!":"string"}),
    "visual.inspect": ("Inspect the paused image, HUD obstacles, control hits, focus and submitted camera. Optional x,y and placement width,height use canvas units.",
                       {"x":"number","y":"number","width":"integer","height":"integer"}),
    "visual.wait": ("Advance to the next rendered frame matching when (world, name, state, script, waiting, waitKind, ready, camera, panels, hud, map, flying, destination, story). Pause and return the annotated view.",
                    {"when":"object","timeoutMs":"integer","x":"number","y":"number","width":"integer","height":"integer"}),
    "runtime.restore": ("Recover last working sources, packages, and the test slot, relaunching a dead preview.", {}),
    "runtime.pause": ("Pause at a frame boundary.", {}),
    "runtime.step": ("Advance one presented frame and pause.", {}),
    "runtime.resume": ("Advance N frames and pause, or run continuously if omitted.", {"frames":"integer"}),
}
WRITES = {method for method in METHODS if not method.startswith("sdk.")} - {
    "session.inspect","project.read","trace.inspect","capabilities.audit","capabilities.inspect","scope.inspect","reload.plan","registry.resolve","trace.explain","capture.diff","visual.inspect"}


def schema(method):
    desc, fields = METHODS[method]
    fields = dict(fields, requestId="string")
    if method in WRITES:
        fields.update({"expectedRevision!":"string","expectedGeneration!":"integer"})
    return dict(name=method, description=desc, inputSchema={
        "type":"object", "properties":{k.rstrip("!"):{"type":v} for k,v in fields.items()},
        "required":[k[:-1] for k in fields if k.endswith("!")], "additionalProperties":False})


def validate_id(rid):
    if not isinstance(rid, str) or not re.fullmatch(r"[a-zA-Z0-9_-]{1,128}", rid):
        raise ValueError("Invalid request ID")
    return rid


class Channel:
    def __init__(self, root):
        self.root = Path(root).resolve()
        self.session = json.loads((self.root / "session.json").read_bytes())["sessionId"]

    def send(self, method, args):
        params = dict(args)
        rid = validate_id(params.pop("requestId", uuid.uuid4().hex))
        message = dict(sessionId=self.session, requestId=rid, method=method, params=params)
        out = self.root / "gui/out" / (rid + ".json")
        inbox = self.root / "gui/in" / out.name
        tmp = inbox.with_suffix("." + uuid.uuid4().hex + ".tmp")
        if inbox.exists():
            raise RuntimeError("Request is in flight: " + rid)
        out.unlink(missing_ok=True)
        tmp.write_text(json.dumps(message), encoding="utf-8")
        tmp.rename(inbox)
        deadline = time.monotonic() + (3600 if method=="runtime.crosscheck" else 180)
        while True:
            if out.is_file():
                try:
                    reply = json.loads(out.read_bytes())
                    break
                except PermissionError:
                    pass
            if time.monotonic() >= deadline or not (self.root / "session.json").exists():
                raise TimeoutError("No session reply; retry the same request ID: " + rid)
            time.sleep(.01)
        if reply["sessionId"] != self.session or reply["requestId"] != rid:
            raise RuntimeError("Unrelated session receipt")
        return reply


def serve(channel, methods=METHODS):
    import asyncio
    from mcp.server import Server
    from mcp.server.stdio import stdio_server
    from mcp import types
    server = Server("pal4-vk")

    @server.list_tools()
    async def tools():
        return [types.Tool(**schema(method)) for method in methods]

    @server.call_tool(validate_input=False)
    async def invoke(name, arguments):
        reply = await asyncio.to_thread(channel.send, name, arguments)
        content=[types.TextContent(type="text", text=json.dumps(reply, ensure_ascii=False))]
        if reply["ok"] and name in {"visual.inspect","visual.wait"}:
            import base64,hashlib
            overlay=reply["data"]["overlay"]
            path=Path(overlay["path"]).resolve()
            if path.is_relative_to(channel.root/"observations") and path.is_file():
                pixels=path.read_bytes()
                if hashlib.sha256(pixels).hexdigest()==overlay["sha256"]:
                    content.append(types.ImageContent(type="image",mimeType="image/png",data=base64.b64encode(pixels).decode("ascii")))
        return types.CallToolResult(content=content,
                                    structuredContent=reply, isError=not reply["ok"])

    async def run():
        async with stdio_server() as (read,write):
            await server.run(read, write, server.create_initialization_options())
    asyncio.run(run())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--session", default=os.getenv("PAL4_MOD_SESSION"), required="PAL4_MOD_SESSION" not in os.environ)
    parser.add_argument("method", choices=[*METHODS, "mcp"])
    parser.add_argument("params", nargs="?", default="{}", help="JSON object or '-' for stdin")
    options = parser.parse_args()
    channel = Channel(options.session)
    if options.method == "mcp":
        serve(channel)
    else:
        reply = channel.send(options.method, json.loads(sys.stdin.read() if options.params == "-" else options.params))
        print(json.dumps(reply, ensure_ascii=False, indent=2))
        sys.exit(0 if reply["ok"] else 1)
