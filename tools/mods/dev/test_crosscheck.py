"""Offline orchestration tests. No player, SDK tools, adb or network."""
import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import zipfile

import crosscheck as cc
from iteration import iterate
from project import ProjectError
from protocol import schema
from session import Session


class Local:
    def __init__(self,root):
        self.root=root
        self.path=root/"edit.ts"
        self.path.write_text("old")
        self.active=self.healthy=self.candidate=self.item("old")
        self.player=SimpleNamespace(alive=True,inputs={"0.dat":"slot"},send=self.send)
        self.generation=1
        self.headless=False
        self.timings={}
        self.project=SimpleNamespace(revision=self.path.read_text,verify=lambda c:True,
            _guard=lambda *args:None,_path=lambda n:self.path,drafts={},host="test")
        self.cross_lab=cc.Lab.__new__(cc.Lab)

    def item(self,text):
        root=self.root/text
        root.mkdir()
        (root/"library").mkdir()
        (root/"profile.json").write_text("{}")
        (root/"trust.json").write_text("{}")
        return dict(revision=text,digest=hashlib.sha256(text.encode()).hexdigest(),
                    root=str(root),plan=dict(lock=dict(hooks=[],version=text)),
                    requiresRestart=[],sdk="",reused=[])

    def build(self,revision,edits,save):
        self.path.write_text(edits["edit.ts"])
        self.candidate=self.item(edits["edit.ts"])
        self.timings[self.candidate["root"]]=(0,3000,"cold")
        return self.candidate

    def pid(self):
        return 123

    def send(self,op,**kw):
        if op=="reload.plan":
            return dict(hot=True,applied=False,digest=self.candidate["digest"],generation=self.generation)
        return self.status()

    def status(self):
        return dict(generation=self.generation,lockSha256=self.active["digest"],paused=True,pinned=False,
                    lock=self.active["plan"]["lock"])

    def apply(self,candidate):
        self.active=candidate
        self.generation+=1
        return dict(nativeGeneration=self.generation,lock=candidate["digest"],pid=self.pid())

    def cross(self):
        return Session.call(self,"runtime.crosscheck",dict(expectedRevision="old",expectedGeneration=1,
                                                       edits={"edit.ts":"new"}))


class Tests(unittest.TestCase):
    def setUp(self):
        temp=TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name)
        self.s=Local(self.root)
        self.calls=[]
        self.fail=set()

        def replay(session,profile,out,android):
            self.calls.append((profile.name,android))
            if out.name in self.fail:
                raise ValueError("private replay rejected")
            c=session.healthy if profile.name=="restore" else session.active
            return dict(lock=c["digest"],source="slot",combatSeed=1,after=42),dict(events=8)

        self.s.cross_lab.replay=replay
        mock=patch.object(cc,"fixture")
        mock.start()
        self.addCleanup(mock.stop)

    def test_success(self):
        result=self.s.cross()
        self.assertTrue(result["crosscheck"]["verified"])
        self.assertEqual(self.s.healthy["revision"],"new")
        self.assertEqual(self.calls,[("candidate",False),("candidate",True)])
        self.assertEqual(len(list(self.root.glob("crosschecks/*/verified.json"))),1)

    def test_desktop_rejection_does_not_contact_emulator(self):
        self.fail.add("windows")
        with self.assertRaises(ProjectError) as raised:self.s.cross()
        self.assertEqual(self.calls,[("candidate",False)])
        self.assertEqual(raised.exception.diagnostic["rollback"]["runtime"],"restored")
        self.assertEqual(self.s.path.read_text(),"old")

    def test_device_recovery(self):
        self.fail.add("android")
        with self.assertRaises(ProjectError) as raised:self.s.cross()
        info=raised.exception.diagnostic
        self.assertEqual(self.calls[-1],("restore",True))
        self.assertEqual(info["cause"]["androidRecovery"],"previous lock replayed")
        self.assertEqual(self.s.path.read_text(),"old")
        self.assertEqual(self.s.generation,3)
        self.assertEqual(self.s.active,self.s.healthy)

    def test_unverified_rollback(self):
        self.fail.update(("android","restored"))
        with self.assertRaises(ProjectError) as raised:self.s.cross()
        self.assertTrue(raised.exception.diagnostic["cause"]["androidRecovery"].startswith("unconfirmed"))
        self.assertEqual(self.s.path.read_text(),"old")
        self.assertFalse(list(self.root.glob("crosschecks/*/verified.json")))

    def test_concurrent_editor(self):
        original=self.s.cross_lab.replay
        def edit(*args):
            if args[2].name=="android":self.s.path.write_text("external")
            return original(*args)
        self.s.cross_lab.replay=edit
        with self.assertRaises(ProjectError) as raised:self.s.cross()
        self.assertEqual(self.s.path.read_text(),"external")
        self.assertEqual(raised.exception.diagnostic["rollback"]["retained"],["edit.ts"])

    def test_profile_and_replay_input_drift(self):
        for field in ("source","lock","combatSeed"):
            row=dict(source="slot",lock=self.s.active["digest"],combatSeed=1)
            other=dict(row)
            other[field]="unexpected"
            with self.assertRaises(ProjectError):cc.validate(other,self.s.active,"slot")
            with self.assertRaises(ProjectError):cc.parity(row,other)
        with self.assertRaises(ProjectError):cc.parity(dict(after=2),dict(after=3))

    def test_gates(self):
        fields=schema("runtime.crosscheck")["inputSchema"]
        self.assertEqual(set(fields["required"]),{"expectedGeneration","expectedRevision"})
        self.assertNotIn("adb",fields["properties"])
        for bad in ("usb0","127.0.0.1:5555","emulator-4; rm",""):
            with self.assertRaises(ProjectError):cc.emulator(bad,"lab")
        args=dict(expectedRevision="old",expectedGeneration=1)
        for extra in (dict(expectedGeneration=0),dict(expectedRevision="stale"),dict(adb="/path")):
            with self.assertRaises(ProjectError):Session.call(self.s,"runtime.crosscheck",args|extra)
        self.s.cross_lab=None
        with self.assertRaises(ProjectError):self.s.cross()
        self.assertEqual(self.calls,[])

    def test_unsigned_payload_mismatch(self):
        name="test.base"
        archive=self.root/(name+".p4mod")
        payload=b"P4MOD1\r\n"+bytes(range(20))
        signed=payload+b"A"*64
        with zipfile.ZipFile(self.root/"base.apk","w") as z:
            z.writestr("assets/mods/packages/"+archive.name,signed)
            z.writestr("assets/mods/index.json",json.dumps({"base":name,"packages":[dict(
                id=name,system=True,key="a"*64,size=len(signed),sha256=hashlib.sha256(signed).hexdigest())]}))
        pin=cc.pins(self.root/"base.apk")
        archive.write_bytes(b"X"+signed[1:])
        with self.assertRaises(ProjectError):cc.bind_base(pin,self.root,dict(base=name),{})
        archive.write_bytes(payload+b"B"*64)
        trust={}
        cc.bind_base(pin,self.root,dict(base=name),trust)
        self.assertEqual(trust[name],"a"*64)
        self.assertEqual(archive.read_bytes(),signed)

    def test_normal_iteration_is_local(self):
        reply=iterate(self.s,"old",{"edit.ts":"new"},False)
        self.assertNotIn("crosscheck",reply)
        self.assertEqual(self.calls,[])

    def test_rejected_preflight_never_switches(self):
        self.s.player.send=lambda op,**kw:dict(hot=False,boundary="chapter")
        with self.assertRaises(ProjectError):self.s.cross()
        self.assertEqual(self.s.generation,1)
        self.assertEqual(self.s.path.read_text(),"old")
        self.assertFalse(self.calls)

    def test_retry_uses_existing_receipt(self):
        self.s.id="lab"
        self.s.call=lambda method,params:Session.call(self.s,method,params)
        (self.root/"ledger").mkdir()
        request=dict(sessionId="lab",requestId="one",method="runtime.crosscheck",
                     params=dict(expectedGeneration=1,expectedRevision="old",edits={"edit.ts":"new"}))
        reply=Session.handle(self.s,request)
        self.assertTrue(reply["ok"],reply)
        self.assertEqual(Session.handle(self.s,request),reply)
        request["params"]["edits"]["edit.ts"]="unrelated"
        self.assertEqual(Session.handle(self.s,request)["error"]["code"],"request.conflict")
        self.assertEqual(len(self.calls),2)


async def stdio():
    import os,sys
    from mcp import ClientSession,StdioServerParameters
    from mcp.client.stdio import stdio_client
    server=StdioServerParameters(command=sys.executable,
        args=["-B",str(Path(__file__).resolve()),"--mock-stdio"],env=dict(os.environ))
    async with stdio_client(server) as streams:
        async with ClientSession(*streams) as client:
            await client.initialize()
            name="runtime.crosscheck"
            assert name in {item.name for item in (await client.list_tools()).tools}
            args=dict(requestId="once",expectedRevision="old",expectedGeneration=1,edits={"edit.ts":"new"})
            receipt=(await client.call_tool(name,args)).structuredContent
            assert receipt["ok"] and receipt["data"]["crosscheck"]["verified"]
            assert (await client.call_tool(name,args)).structuredContent==receipt
            args["expectedGeneration"]=2
            assert (await client.call_tool(name,args)).structuredContent["error"]["code"]=="request.conflict"
    print("PASS: real MCP stdio, test doubles for both players")


if __name__=="__main__":
    import sys
    if sys.argv[1:]==["--stdio"]:
        import asyncio
        asyncio.run(stdio())
    elif sys.argv[1:]==["--mock-stdio"]:
        from protocol import serve
        test=Tests()
        test.setUp()
        s=test.s
        s.id="mock"
        (s.root/"ledger").mkdir()
        s.call=lambda method,params:Session.call(s,method,params)
        def send(method,arguments):
            params=dict(arguments)
            return Session.handle(s,dict(sessionId=s.id,requestId=params.pop("requestId"),method=method,params=params))
        try:
            serve(SimpleNamespace(send=send),["runtime.crosscheck"])
        finally:
            test.doCleanups()
    else:
        unittest.main()
