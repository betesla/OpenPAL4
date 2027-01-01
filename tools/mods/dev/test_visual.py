import base64
import hashlib
import tempfile
import unittest
import json
from io import BytesIO
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from PIL import Image

from project import ProjectError
from player import Player
from protocol import schema, WRITES
from visual import at_point, contains, observe, report, suggest, validate
from visual_android import Android, decode_capture


def fixture():
    return dict(schema=1,viewport=[1200,600],image=[800,600],origin=[200,0],scale=1,
                regions=[dict(page="hud.rml",name="portrait",rect=[700,0,100,125])],
                controls=[dict(owner="unit",panel="fixture",id="reset",rect=[692,60,98,44],
                               center=[741,82],hit=True,overlap=[dict(name="portrait")])],
                toggle=dict(rect=[680,8,118,40]),truncated=False)


class VisualTests(unittest.TestCase):
    def test_activation_requires_fresh_presentation(self):
        with tempfile.TemporaryDirectory() as tmp:
            player=object.__new__(Player)
            player.root=Path(tmp)
            player.process=SimpleNamespace(poll=lambda:None)
            rendered=8
            def reply(path,command):
                result=dict(id=command["id"],frame=rendered,visual={"schema":1})
                (path.parent/"reply.json").write_text(json.dumps(result),encoding="utf8")
            with patch("player.atomic",reply):
                self.assertNotIn("visual",player.send("apply"))
                self.assertRaises(ProjectError,player.send,"visual")
                rendered+=1
                self.assertIn("visual",player.send("visual"))

    def test_code_authorization(self):
        class Machine(Android):
            def shell(self, command, payload=None):
                self.marker=json.loads(payload)
            def exchange(self,query,timeout):
                return query,None
        with tempfile.TemporaryDirectory() as tmp:
            original=Path(tmp)/"candidate.p4mod"
            before=b"P4MOD1\r\n"+bytes(range(120))
            original.write_bytes(before)
            options=SimpleNamespace(package="local.dev",adb="adb",serial="fake",output=Path(tmp),
                                    signed_post=True,code_package=[original])
            self.assertRaises(ProjectError,Machine,options)
            options.signed_code=True
            options.signed_post=False
            phone=Machine(options)
            phone.arm()
            self.assertEqual(phone.marker,{"signedCodeReload":True})
            original.write_bytes(before+b"late change")
            digest,=phone.code("code.status",{})["available"]
            params=dict(packageSha256=digest,expectedGeneration=1,expectedLock="a"*64)
            for method in ("code.plan","code.apply"):
                self.assertEqual(bytes.fromhex(phone.code(method,params)["archive"]),before)
            self.assertRaises(ProjectError,phone.post,"post.apply",params)
            self.assertRaises(ProjectError,phone.code,"post.apply",params)
            for bad in ({"expectedGeneration":False},{"packageSha256":"b"*64},{"path":"src/other.ts"}):
                self.assertRaises(ProjectError,phone.code,"code.apply",{**params,**bad})
            options.signed_post=True
            self.assertRaises(ProjectError,Machine(options).post,"post.apply",params)

    def test_binary_adb_capture(self):
        out=BytesIO()
        Image.new("RGB",(5,9),(10,13,10)).save(out,format="BMP")
        raw=out.getvalue()
        self.assertIn(b"\r\n",raw)
        def transfer(data):
            return hashlib.sha256(data).hexdigest().encode()+b"  observation.bmp\n"+base64.encodebytes(data)
        payload=transfer(raw)
        self.assertEqual(decode_capture(payload),raw)
        self.assertEqual(decode_capture(payload.replace(b"\n",b"\r\n")),raw)
        for bad in (payload[:-15],payload+b"?",b"not a hash",transfer(raw[:-1]),
                    transfer(raw.replace(b"\n",b"\r\n")), b"f"*64+payload[64:]):
            self.assertRaises(ProjectError,decode_capture,bad)

    def test_android_private_mailbox(self):
        with tempfile.TemporaryDirectory() as tmp:
            options=SimpleNamespace(adb="adb",serial="private",package="org.pal4.port",output=Path(tmp))
            self.assertRaises(ProjectError,Android,options)
            options.package="org.pal4.port;command"
            self.assertRaises(ProjectError,Android,options)
            options.package="org.pal4.port.preview"
            class Simulated(Android):
                def shell(self,command,payload=None):
                    if payload:
                        req=json.loads(payload)
                        self.assert_request=(req["op"],req["when"])
                        self.reply=dict(frame=2,scene={"waiting":True},sceneFrame=2,sceneSerial=1,
                                        steps=2,unavailable=1,capture="observation.bmp",id=req["id"],visual=fixture())
                        return b""
                    if "sha256sum observation.bmp && base64 observation.bmp" in command:
                        out=BytesIO()
                        Image.new("RGB",(800,600),"white").save(out,format="BMP")
                        raw=out.getvalue()
                        return hashlib.sha256(raw).hexdigest().encode()+b"  observation.bmp\r\n"+base64.encodebytes(raw)
                    return json.dumps(self.reply).encode()
            device=Simulated(options)
            received=device.wait({"waiting":True},10)
            self.assertEqual(device.assert_request,("wait",{"waiting":True}))
            self.assertEqual(received["unavailable"],1)
            self.assertTrue(Path(received["overlay"]["path"]).is_file())

    def test_game_units_and_overlap_do_not_change_dispatch(self):
        view=fixture()
        answer=at_point(view,741,82)
        self.assertTrue(answer["controls"][0]["hit"])
        self.assertEqual(answer["regions"][0]["name"],"portrait")
        self.assertFalse(contains(view["controls"][0]["rect"],790,82))
        self.assertFalse(contains(view["controls"][0]["rect"],741,104))
        self.assertTrue(at_point(view,685,12)["toggle"])
        self.assertRaises(ProjectError,at_point,view,None,1)
        self.assertRaises(ProjectError,at_point,view,float("nan"),2)

    def test_safe_space(self):
        view=fixture()
        view["regions"].append(dict(rect=[0,0,700,80.1]))
        self.assertEqual(suggest(view,98,44),[0,81,98,44])
        self.assertIsNone(suggest(view,800,600))
        self.assertRaises(ProjectError,suggest,view,47,40)
        view["truncated"]=True
        self.assertIsNone(suggest(view,98,44))

    def test_conditions(self):
        validate({"world":"Q04","state":1,"waiting":True,"waitKind":"external","panels":False},1)
        self.assertRaises(ProjectError,validate,{"state":True},1)
        self.assertRaises(ProjectError,validate,{"world":4},1)
        self.assertRaises(ProjectError,validate,{"garbage":1},1)
        self.assertRaises(ProjectError,validate,{},90001)
        self.assertIn("visual.wait",WRITES)
        self.assertNotIn("visual.inspect",WRITES)
        self.assertIn("expectedGeneration",schema("visual.wait")["inputSchema"]["required"])

    def test_image_mapping_and_stale_receipts(self):
        with tempfile.TemporaryDirectory() as temp:
            folder=Path(temp)
            source=folder/"frame-9.bmp"
            Image.new("RGB",(800,600),"black").save(source)
            state=dict(frame=9,scene={},sceneFrame=9,sceneSerial=1,steps=4,unavailable=2,
                       paused=True,capture=source.name,visual=fixture())
            result=report(state,source,folder/"proof",dict(x=741,y=82))
            with Image.open(result["overlay"]["path"]) as img:
                self.assertEqual(img.getpixel((round((200+692)*800/1200),60)),(255,81,81))
                self.assertEqual(img.getpixel((692,60)),(0,0,0))
            class Player:
                root=folder
                def send(self,op,**params):
                    return dict(state,frame=10)
            self.assertRaises(ProjectError,observe,Player(),folder,False,{})


if __name__=="__main__":
    unittest.main()
