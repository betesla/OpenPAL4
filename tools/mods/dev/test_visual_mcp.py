"""Real MCP stdio/PNG protocol check with a synthetic player (never starts a game)."""
import asyncio
import base64
import hashlib
import os
from pathlib import Path
import sys
import tempfile

from PIL import Image

from test_visual import fixture
from visual_session import Installed,TOOLS,serve


class Frames:
    epoch=1
    def __init__(self,root):
        self.root=root
        self.frame=1

    def send(self,op,**kwargs):
        if op=="wait":
            self.frame+=1
        file="frame-%d.bmp"%self.frame
        Image.new("RGB",(800,600),"white").save(self.root/file)
        return dict(frame=self.frame,paused=True,capture=file,lockSha256="unit",scene={"state":1},
                    sceneSerial=1,sceneFrame=self.frame,steps=1,unavailable=0,visual=fixture())


async def client():
    from mcp import ClientSession,StdioServerParameters
    from mcp.client.stdio import stdio_client
    program=StdioServerParameters(command=sys.executable,args=["-B",str(Path(__file__).resolve()),"server"],env=dict(os.environ))
    async with stdio_client(program) as streams:
        async with ClientSession(*streams) as mcp:
            await mcp.initialize()
            assert {t.name for t in (await mcp.list_tools()).tools}==set(TOOLS)
            bad=await mcp.call_tool("visual.wait",{})
            assert bad.isError
            args=dict(expectedRevision="unit",expectedGeneration=1,requestId="unit",when={"state":1})
            for method,params in (("visual.wait",args),("visual.wait",args),("visual.inspect",{})):
                reply=await mcp.call_tool(method,params)
                data=reply.structuredContent["data"]
                assert not reply.isError and data["frame"]==2
                png=reply.content[1]
                assert png.mimeType=="image/png"
                assert hashlib.sha256(base64.b64decode(png.data,validate=True)).hexdigest()==data["overlay"]["sha256"]
            changed=await mcp.call_tool("visual.wait",{**args,"when":{"state":3}})
            assert changed.isError and changed.structuredContent["error"]["code"]=="request.conflict"
    print("PASS: MCP stdio, replay guard, structured observation and matching PNG (synthetic host)")


if __name__=="__main__":
    if sys.argv[1:]==["server"]:
        with tempfile.TemporaryDirectory() as tmp:
            serve(Installed(Path(tmp),Frames(Path(tmp)),"unit"),TOOLS)
    else:
        asyncio.run(client())
