"""One private debuggable Android app, no sockets, no on-device shell service."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import re
import subprocess
import threading
import time
import uuid

from player import require
from project import ProjectError
from protocol import schema
from visual import report,validate,validate_options

PRIVATE = "files/mods/preview"
SAFE = f"test ! -L files && test ! -L files/mods && test ! -L {PRIVATE} && "


def decode_capture(payload):
    # adb shell -T can translate LF into CRLF on a Windows host. Do not
    # attempt to undo it on arbitrary pixels (which can contain real CRLF).
    header, sep, body = payload.partition(b"\n")
    require(sep and re.fullmatch(rb"[0-9a-f]{64} +observation[.]bmp", header.rstrip(b"\r")),
            "preview.transfer", "Missing device capture digest")
    try:
        image = base64.b64decode(b"".join(body.splitlines()), validate=True)
    except ValueError as exc:
        raise ProjectError("preview.transfer", "Malformed capture transfer") from exc
    require(image[:2] == b"BM" and len(image) >= 54 and int.from_bytes(image[2:6], "little") == len(image)
            and hashlib.sha256(image).hexdigest().encode() == header[:64],
            "preview.transfer", "Incomplete or modified device capture")
    return image


class Android:
    def __init__(self,args):
        require(re.fullmatch(r"[a-zA-Z][a-zA-Z0-9_.]*",args.package) and args.package!="org.pal4.port",
                "preview.package","Use a separate MOD development application ID")
        self.adb=[str(args.adb),"-s",args.serial]
        self.package=args.package
        self.root=args.output.resolve()
        self.lock=threading.Lock()
        self.latest=None
        self.signed_post=getattr(args,"signed_post",False)
        self.signed_code=getattr(args,"signed_code",False)
        self.packages=self.snapshots("post", self.signed_post, getattr(args,"post_package",[]) or [])
        self.code_packages=self.snapshots("code", self.signed_code, getattr(args,"code_package",[]) or [])

    @staticmethod
    def snapshots(kind,authorized,selected):
        packages={}
        require(len(selected)<=16 and (authorized or not selected),"preview.package",
                f"Opt into --signed-{kind} and select up to 16 local .p4mod files")
        for file in selected:
            require(file.suffix==".p4mod" and not file.is_symlink() and file.is_file() and
                    file.stat().st_size<=1<<20,"preview.package","Expected a regular .p4mod up to 1 MiB")
            with file.open("rb") as f:
                blob=f.read((1<<20)+1)
            require(blob.startswith(b"P4MOD1\r\n") and 76<len(blob)<=1<<20,
                    "preview.package","Not a P4MOD1 archive")
            # Only these immutable snapshots can be selected by a tool caller.
            # Authenticity is checked against the running game's trust, not here.
            packages[hashlib.sha256(blob).hexdigest()]=blob
        return packages

    def shell(self,command,payload=None):
        # No user-supplied paths, conditions or strings enter device shell syntax.
        # Only app-private names below are used after the validated application ID.
        args=[*self.adb,"shell","-T","run-as",self.package,"sh","-c","'"+command+"'"]
        return subprocess.run(args,input=payload,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
                              timeout=15,check=True).stdout

    def arm(self):
        grants={}
        if self.signed_post:grants["signedPostReload"]=True
        if self.signed_code:grants["signedCodeReload"]=True
        marker=json.dumps(grants,separators=(",",":")).encode() if grants else b'1'
        self.shell(SAFE+f"mkdir -p {PRIVATE} && cd {PRIVATE} && "
                   "test ! -L preview.json && test ! -d preview.json && test ! -L marker.tmp && "
                   "test ! -e marker.tmp && set -C && cat > marker.tmp && mv marker.tmp preview.json",marker)

    def disarm(self):
        self.shell(SAFE+f"rm -f {PRIVATE}/preview.json")

    def post(self,method,options):
        require(self.signed_post and method in {"post.status","post.plan","post.apply"},
                "preview.readonly","Post preview was not selected")
        return self.revise(method,options,self.packages)

    def code(self,method,options):
        require(self.signed_code and method in {"code.status","code.plan","code.apply"},
                "preview.readonly","Code preview was not selected")
        return self.revise(method,options,self.code_packages)

    def revise(self,method,options,packages):
        query=dict(id=uuid.uuid4().hex,op=method)
        if method.endswith(".status"):
            require(not options,"request.invalid","No options expected")
        else:
            require(set(options)=={"expectedGeneration","expectedLock","packageSha256"} and
                    type(options["expectedGeneration"]) is int and options["expectedGeneration"]>0 and
                    isinstance(options["expectedLock"],str) and re.fullmatch("[0-9a-f]{64}",options["expectedLock"]) and
                    isinstance(options["packageSha256"],str) and options["packageSha256"] in packages,
                    "request.invalid","Select an authorized archive digest and live generation/lock")
            query.update(expectedGeneration=options["expectedGeneration"],expectedLock=options["expectedLock"],
                         archive=packages[options["packageSha256"]].hex())
        with self.lock:
            reply,_=self.exchange(query,90000)
            return {**reply,"available":sorted(packages)}

    def exchange(self,query,timeout):
        payload=json.dumps(query).encode()
        limit=8192 if query["op"]=="wait" else (2<<20)+8192
        require(len(payload)<=limit,"preview.size","Request exceeds device inbox limit")
        self.shell(SAFE+f"cd {PRIVATE} && test -f preview.json && "
                   "test ! -L preview.json && test ! -e command.json && test ! -L command.json && "
                   "test ! -e command.tmp && test ! -L command.tmp && set -C && "
                   "cat > command.tmp && mv command.tmp command.json",payload)
        deadline=time.monotonic()+timeout/1000+15
        while time.monotonic()<deadline:
            data=self.shell(SAFE+f"cd {PRIVATE} && if test -f reply.json && test ! -L reply.json; then cat reply.json; fi")
            if data:
                reply=json.loads(data)
                if reply.get("id")==query["id"]:
                    break
            time.sleep(.12)
        else:
            raise ProjectError("preview.timeout","No reply; recheck live lock before retrying")
        if "error" in reply:
            raise ProjectError(reply["error"]["code"],reply["error"]["message"])
        return reply,data

    def wait(self,when,timeout,options=None):
        validate(when,timeout)
        validate_options(options or {})
        ident=uuid.uuid4().hex
        with self.lock:
            reply,data=self.exchange(dict(id=ident,op="wait",when=when,timeoutMs=timeout),timeout)
            require(reply["capture"]=="observation.bmp","preview.path","Unexpected capture name")
            # One client per device. The file is complete before the atomic receipt.
            image=decode_capture(self.shell(
                SAFE+f"cd {PRIVATE} && test -f observation.bmp && test ! -L observation.bmp && "
                "sha256sum observation.bmp && base64 observation.bmp"))
            require(self.shell(SAFE+f"cd {PRIVATE} && test ! -L reply.json && cat reply.json")==data,
                    "preview.stale","Another consumer replaced the frame")
            folder=self.root/ident
            folder.mkdir(parents=True)
            source=folder/"source.bmp"
            source.write_bytes(image)
            self.latest=report(reply,source,folder/"observation",options)
            return self.latest


def serve(device):
    import asyncio
    from mcp import types
    from mcp.server import Server
    from mcp.server.stdio import stdio_server
    server=Server("pal4-vk-android-observer")

    @server.list_tools()
    async def tools():
        tool=schema("visual.wait")
        params=tool["inputSchema"]
        # Reading this mailbox never pauses, mutates or activates the app.
        params["required"]=[]
        for key in ("expectedRevision","expectedGeneration","requestId"):
            params["properties"].pop(key,None)
        tool["description"]="Read the next Android VK presentation meeting scene conditions. Does not pause the game."
        listed=[types.Tool(**tool)]
        for kind,enabled,packages in (("post",device.signed_post,device.packages),
                                      ("code",device.signed_code,device.code_packages)):
            if not enabled:continue
            target="signed guest code" if kind=="code" else "signed post graph"
            for action,summary in (("status","Inspect current lock, generation and allowed archive hashes"),
                                   ("plan",f"Stage {target} without publishing"),
                                   ("apply",f"Revalidate and activate {target} in memory until exit")):
                if action!="status" and not packages:continue
                name=kind+"."+action
                fields={} if action=="status" else {
                    "expectedGeneration":{"type":"integer","minimum":1},
                    "expectedLock":{"type":"string","pattern":"^[0-9a-f]{64}$"},
                    "packageSha256":{"type":"string","enum":sorted(packages)}}
                listed.append(types.Tool(name=name,description=summary,inputSchema=dict(
                    type="object",properties=fields,required=list(fields),additionalProperties=False)))
        return listed

    @server.call_tool()
    async def call(name,arguments):
        try:
            if name.startswith(("post.","code.")):
                handler=device.post if name.startswith("post.") else device.code
                answer=await asyncio.to_thread(handler,name,arguments)
                return types.CallToolResult(content=[types.TextContent(type="text",text=json.dumps(answer,ensure_ascii=False))],
                                            structuredContent=answer)
            require(name=="visual.wait","method.unknown",name)
            answer=await asyncio.to_thread(device.wait,arguments.get("when",{}),arguments.get("timeoutMs",30000),arguments)
            png=Path(answer["overlay"]["path"]).read_bytes()
            return types.CallToolResult(content=[
                types.TextContent(type="text",text=json.dumps(answer,ensure_ascii=False)),
                types.ImageContent(type="image",mimeType="image/png",data=base64.b64encode(png).decode("ascii"))],
                structuredContent=answer)
        except (ProjectError,subprocess.SubprocessError,OSError,ValueError) as exc:
            return types.CallToolResult(content=[types.TextContent(type="text",text=str(exc))],isError=True)

    async def run():
        async with stdio_server() as (read,write):
            await server.run(read,write,server.create_initialization_options())
    asyncio.run(run())


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--adb",default="adb")
    p.add_argument("--serial",required=True)
    p.add_argument("--package",required=True)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--signed-post",action="store_true",help="Explicitly opt in at arm AND mcp startup")
    p.add_argument("--signed-code",action="store_true",help="Allow signed script changes at arm AND mcp startup")
    p.add_argument("--code-package",action="append",type=Path,help="Immutable signed script extension (repeatable)")
    p.add_argument("--post-package",action="append",type=Path,help="Immutable local signed post extension (repeatable)")
    p.add_argument("method",choices=["arm","disarm","wait","mcp"])
    p.add_argument("--when",default="{}",type=json.loads)
    p.add_argument("--timeout",type=int,default=30000)
    args=p.parse_args()
    device=Android(args)
    if args.method=="mcp":
        serve(device)
    elif args.method=="wait":
        print(json.dumps(device.wait(args.when,args.timeout),ensure_ascii=False))
    else:
        getattr(device,args.method)()
