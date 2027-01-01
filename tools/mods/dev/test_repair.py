"""Offline tests with the real session, project snapshots, IPC and optional MCP stdio.
The build host and preview are deliberate test doubles. No engine or player is run.
"""
import asyncio
from concurrent.futures import ThreadPoolExecutor
import importlib.util
import json
from pathlib import Path
import sys
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import project
import protocol
import session


class Preview:
    def __init__(self, *_):
        self.alive = self.fail = False
        self.epoch = 0
        self.pid = 1

    def start(self, candidate):
        self.epoch += 1
        self.alive = True
        self.state = dict(lock=candidate["plan"]["lock"],
                          lockSha256="wrong" if self.fail else candidate["digest"])
        return self.state

    def send(self, op):
        assert op == "status" and self.alive
        return self.state

    def close(self):
        self.alive = False


class Repair(unittest.TestCase):
    path = "author.test/source.ts"

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.ws = root / "project"
        self.tools = root / "tools"
        self.tools.mkdir()
        for name in ("build.py","compile.cjs","wasm.py","sign.cjs","host","clang","key"):
            (self.tools / name).write_text(name)
        for name in ("local.base","author.test"):
            package = self.ws / name
            package.mkdir(parents=True)
            (package / "mod.json").write_text(json.dumps({"id":name}))
        self.profile = self.ws / "profile.json"
        self.profile.write_text(json.dumps(dict(base="local.base",enabled=["author.test"])))
        (self.ws / self.path).write_text("bad")
        self.args = SimpleNamespace(session=root/"session",workspace=self.ws,bridge=self.tools/"host",
                                    host=self.tools/"host",clang=self.tools/"clang",key=self.tools/"key",
                                    repair_on_error=True)
        for p in [patch.object(project,"TOOLS",self.tools),patch.object(project,"run",self.host),
                  patch.object(session,"Headless",Preview)]:
            p.start()
            self.addCleanup(p.stop)
        self.reject_plan = False

    def host(self, cmd):
        if str(cmd[1]) == "plan":
            if self.reject_plan:
                raise project.ProjectError("build.failed","plan rejected",cause={"code":"resource.choice"})
            return dict(lockSha256="test-lock",lock={"order":["local.base","author.test"]})
        source = Path(cmd[3])
        if source.name == "author.test" and (source/"source.ts").read_text() == "bad":
            raise project.ProjectError("build.failed","syntax",cause={"line":1})
        Path(cmd[4]).write_bytes(b"not a package")
        Path(cmd[cmd.index("--sdk")+1]).mkdir()
        return {"publicKey":"test"}

    def serve(self):
        s = self.s = session.Session(self.args)
        pool = ThreadPoolExecutor(max_workers=1)
        worker = pool.submit(s.serve)
        def close():
            (s.root/"stop").touch()
            pool.shutdown()
            worker.result()
        self.addCleanup(close)
        end = time.monotonic()+5
        while not (s.root/"session.json").is_file():
            if worker.done():worker.result()
            self.assertLess(time.monotonic(),end)
            time.sleep(.01)
        self.channel = protocol.Channel(s.root)
        self.revision = s.project.revision()

    def write(self, method, **kwargs):
        params = dict(expectedRevision=self.revision,expectedGeneration=0)
        params.update(kwargs)
        return self.channel.send(method,params)

    def test_strict_by_default(self):
        self.args.repair_on_error = False
        with self.assertRaises(project.ProjectError):
            session.Session(self.args)

    def test_read_and_repair(self):
        self.serve()
        info = self.channel.send("session.inspect",{})["data"]
        self.assertFalse(info["alive"])
        self.assertFalse(info["lock"])
        self.assertEqual(info["repair"]["next"],"project.check")
        self.assertEqual(info["diagnostic"]["manifest"],"author.test/mod.json")
        self.assertEqual(info["diagnostic"]["cause"],{"line":1})
        self.assertEqual(self.channel.send("project.read",{"path":self.path})["data"]["text"],"bad")
        for method in ("runtime.restore","reload.apply","runtime.iterate","runtime.crosscheck","trace.inspect"):
            self.assertEqual(self.write(method)["error"]["code"],"repair.required")
        self.assertEqual(self.write("runtime.start",digest="x")["error"]["code"],"candidate.stale")
        check = self.write("project.check",edits={self.path:"valid"})
        self.assertEqual(check["data"]["changeDisposition"],"first-start-required")
        self.assertEqual(self.s.player.epoch,0)
        self.assertEqual(self.write("runtime.start",digest="test-lock")["error"]["code"],"revision.stale")
        self.revision = check["projectRevision"]
        self.assertTrue(self.write("project.draft",path=self.path,text="not yet")["ok"])
        self.assertEqual(self.write("runtime.start",digest="test-lock")["error"]["code"],"draft.conflict")
        self.assertTrue(self.write("project.discard",path=self.path)["ok"])
        args = dict(digest="test-lock",requestId="first")
        receipt = self.write("runtime.start",**args)
        self.assertTrue(receipt["ok"],receipt)
        self.assertFalse(receipt["data"]["executed"])
        self.assertEqual(receipt["runtimeGeneration"],1)
        self.assertEqual(receipt,self.write("runtime.start",**args))
        self.assertEqual(self.write("runtime.start",digest="test-lock",expectedGeneration=1)["error"]["code"],"repair.inactive")
        self.assertEqual(self.s.player.epoch,1)
        self.assertNotIn("repair",self.channel.send("session.inspect",{})["data"])

    def test_failed_start_and_tamper(self):
        self.serve()
        self.reject_plan=True
        reply=self.write("project.check",edits={self.path:"valid"})
        self.assertEqual(reply["error"]["stage"],"plan")
        self.revision=reply["projectRevision"]
        self.reject_plan=False
        self.assertTrue(self.write("project.check")["ok"])
        (Path(self.s.candidate["root"])/"profile.json").write_text("{}")
        self.assertEqual(self.write("runtime.start",digest="test-lock")["error"]["code"],"candidate.invalid")
        self.assertEqual(self.s.player.epoch,0)
        self.assertTrue(self.write("project.check")["ok"])
        self.s.player.fail=True
        failure=self.write("runtime.start",digest="test-lock")
        self.assertEqual(failure["error"]["code"],"runtime.lock")
        self.assertEqual(failure["runtimeGeneration"],0)
        self.assertFalse(self.s.player.alive)
        self.assertIsNone(self.s.active)
        self.assertEqual(self.channel.send("session.inspect",{})["data"]["repair"]["next"],"project.check")
        self.assertTrue(self.write("project.check")["ok"])
        self.s.player.fail=False
        self.assertTrue(self.write("runtime.start",digest="test-lock")["ok"])

    def test_changed_profile_still_replies(self):
        self.serve()
        self.profile.write_text("{}")
        result=self.channel.send("session.inspect",{})
        self.assertFalse(result["ok"])
        self.assertEqual(result["revisionError"]["code"],"profile.changed")
        self.assertIsNone(result["projectRevision"])

    def test_start_uses_last_abi(self):
        self.serve()
        first=self.write("project.check",edits={self.path:"function before():number{return 1;}"})
        second=self.write("project.check",expectedRevision=first["projectRevision"],
                          edits={self.path:"function after():number{return 2;}"})
        self.revision=second["projectRevision"]
        self.assertEqual(self.write("runtime.start",digest="test-lock",root="not-allowed")["error"]["code"],
                         "repair.request")
        self.assertTrue(self.write("runtime.start",digest="test-lock")["ok"])
        self.assertEqual(self.s.project.check(self.revision,{})["requiresRestart"],[])

    def test_valid_workspace_does_not_enter_repair(self):
        (self.ws / self.path).write_text("valid")
        self.serve()
        info=self.channel.send("session.inspect",{})
        self.assertTrue(info["data"]["alive"])
        self.assertEqual(info["runtimeGeneration"],1)
        self.assertNotIn("repair",info["data"])

    @unittest.skipUnless(importlib.util.find_spec("mcp"),"MCP Python SDK not installed")
    def test_stdio(self):
        from mcp import ClientSession, StdioServerParameters
        from mcp.client.stdio import stdio_client
        import os
        self.serve()
        async def exercise():
            spec=StdioServerParameters(command=sys.executable,
                args=["-B",str(protocol.__file__),"--session",str(self.s.root),"mcp"],
                env={"PYTHONPATH":os.environ.get("PYTHONPATH","")})
            async with stdio_client(spec) as (reader,writer):
                async with ClientSession(reader,writer) as client:
                    await client.initialize()
                    tools={t.name:t for t in (await client.list_tools()).tools}
                    self.assertEqual(set(tools["runtime.start"].inputSchema["required"]),
                                     {"expectedRevision","expectedGeneration","digest"})
                    async def invoke(method,**args):
                        result=await client.call_tool(method,args)
                        self.assertFalse(result.isError,result)
                        return result.structuredContent
                    before=await invoke("session.inspect")
                    self.assertEqual(before["data"]["repair"]["next"],"project.check")
                    checked=await invoke("project.check",edits={self.path:"ok"},
                                         expectedRevision=before["projectRevision"],expectedGeneration=0)
                    started=await invoke("runtime.start",digest=checked["data"]["digest"],
                                         expectedRevision=checked["projectRevision"],expectedGeneration=0)
                    self.assertEqual(started["runtimeGeneration"],1)
                    self.assertTrue((await invoke("session.inspect"))["data"]["alive"])
        asyncio.run(asyncio.wait_for(exercise(),30))


if __name__=="__main__":
    unittest.main()
