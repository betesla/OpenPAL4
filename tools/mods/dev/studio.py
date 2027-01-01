"""Open an isolated VK preview + editor and print its session-specific MCP config."""
import argparse
import asyncio
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import tomllib
import uuid

from player import HERE, atomic
from session import Session


def write_config(root, python_modules, lab=False):
    server = dict(command=sys.executable,
                  args=["-B",str(HERE / "protocol.py"),"--session",str(root),"mcp"],
                  tool_timeout_sec=3660 if lab else 180)
    text = "[mcp_servers.pal4_vk]\n"
    for key, value in server.items():
        text += f"{key} = {json.dumps(value, ensure_ascii=False)}\n"
    if python_modules:
        text += "\n[mcp_servers.pal4_vk.env]\nPYTHONPATH = " + json.dumps(str(python_modules),ensure_ascii=False) + "\n"
    file = root / "mcp.toml"
    file.write_text(text, encoding="utf-8")
    return file


async def check_server(file, session_id):
    from mcp import ClientSession, StdioServerParameters
    from mcp.client.stdio import stdio_client
    from protocol import METHODS
    entry = tomllib.loads(file.read_text("utf-8"))["mcp_servers"]["pal4_vk"]
    entry.pop("tool_timeout_sec")
    async with stdio_client(StdioServerParameters(**entry)) as (reader, writer):
        async with ClientSession(reader, writer) as client:
            await client.initialize()
            methods = {tool.name for tool in (await client.list_tools()).tools}
            reply = (await client.call_tool("session.inspect", {})).structuredContent
            if methods != set(METHODS) or not reply["ok"] or reply["sessionId"] != session_id:
                raise RuntimeError("MCP did not reach the private editor session")
            atomic(file.with_name("mcp-tested.json"), dict(methods=sorted(methods), reply=reply))


def run(args):
    settings = json.loads(args.config.read_bytes())
    def local(name):
        path = Path(settings[name])
        if not path.is_absolute():
            raise ValueError("Expected a local absolute path: "+name)
        return path.resolve(strict=True)

    for name in tuple(os.environ):
        if name.upper().startswith(("PAL4_", "VK_", "SDL_")):
            del os.environ[name]
    for setting, variable in (("nodeModules","NODE_PATH"),("pythonModules","PYTHONPATH")):
        if setting in settings:
            os.environ[variable] = str(local(setting))
    if "pythonModules" in settings:
        sys.path.insert(0, str(local("pythonModules")))
    editor = local("editor")
    folder = args.config.resolve().parent / "sessions" / "editor" / uuid.uuid4().hex
    folder.mkdir(parents=True)
    lab=local("crossLab") if "crossLab" in settings else None
    if lab:
        # Keep the signing identity stable across launches of this private lab.
        key=local("crossKey")
    else:
        key = folder / "development.pem"
        subprocess.run(["node",HERE.parent / "sign.cjs","keygen",key], check=True, cwd=folder)
    root = folder / "preview"
    options = argparse.Namespace(session=root, workspace=args.workspace, exe=local("exe"),
                                 host=local("host"), slot=local("original"), data=local("data"),
                                 key=key, cross_lab=lab, clang=local("clang"), visible=not args.check, story=False,
                                 surface=args.surface or (local("surface") if "surface" in settings else None))
    options.repair_on_error = getattr(args,"repair_on_error",False)
    if args.check and options.repair_on_error:
        raise ValueError("--check requires a working preview; do not combine with --repair-on-error")
    session = Session(options)
    with ThreadPoolExecutor(max_workers=1) as worker:
        job = worker.submit(session.serve)
        try:
            deadline = time.monotonic()+150
            while not (root / "session.json").exists():
                if job.done():
                    job.result()
                    raise RuntimeError("Preview stopped during startup")
                if time.monotonic() > deadline:
                    raise TimeoutError("VK preview not ready")
                time.sleep(.05)
            snippet = write_config(root, settings.get("pythonModules"),bool(lab))
            print("MCP:", snippet, "\nWorkspace:", session.project.workspace, flush=True)
            if session.repairing:
                print("No preview yet: session.inspect → project.check → runtime.start", flush=True)
            if args.check:
                # The combat helpers also have a verify.py on sys.path.
                sys.path.insert(0, str(HERE.parent))
                from dev.verify import editor_test
                asyncio.run(check_server(snippet,session.id))
                editor_test(root, editor)
                print("PASS: editor + MCP + VK", flush=True)
            else:
                subprocess.run([editor / "pal4_editor.exe", f"--user-settings={root / 'editor-settings.json'}"],
                               env=dict(os.environ, PAL4_MOD_SESSION=str(root)), cwd=root, check=True)
        finally:
            (root / "stop").touch()
            job.result(timeout=170)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("config", type=Path)
    cli.add_argument("--workspace", type=Path, help="Reuse a private editable project, not an installed package")
    cli.add_argument("--surface", type=Path, help="Engine functions.json matching this preview host")
    cli.add_argument("--check", action="store_true", help="Exercise MCP, the editor probe and automated editor UI")
    cli.add_argument("--repair-on-error",action="store_true",help="Keep MCP available if the initial package check fails")
    run(cli.parse_args())
