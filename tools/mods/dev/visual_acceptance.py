"""Drive real VK presentations from existing immutable test generations. No package changes."""
import argparse
import json
from pathlib import Path
import sys

from player import Player, atomic, require
from visual import observe

PORTS=Path(__file__).resolve().parents[1]/"ports"
sys.path.insert(0,str(PORTS))
from flight import MapSession, check


def read(path):
    return json.loads(path.read_bytes())


async def installed_mcp(opts):
    import base64
    import hashlib
    import os
    from mcp import ClientSession, StdioServerParameters
    from mcp.client.stdio import stdio_client
    digest=read(opts.layout/"layout.json")["proof"]["1.0.1"]["lock"]
    generation=next(root for root in (opts.layout/"manager/generations").glob("candidate-*")
                    if read(root/"plan.json")["lockSha256"]==digest)
    server=StdioServerParameters(command=sys.executable,env=dict(os.environ),args=[
        "-B",str(Path(__file__).with_name("visual_session.py").resolve()),
        "--candidate",str(generation),"--exe",str(opts.exe),"--data",str(opts.data),
        "--output",str(opts.out/"service"),"--slot",str(opts.layout/"1.0.1/checkpoint/0.dat")])
    async with stdio_client(server) as streams:
        async with ClientSession(*streams) as client:
            await client.initialize()
            tools={t.name for t in (await client.list_tools()).tools}
            require(tools=={"session.inspect","visual.inspect","visual.wait"},"visual.tools",str(tools))
            info=(await client.call_tool("session.inspect",{})).structuredContent
            require(info["ok"] and info["projectRevision"]==digest,"visual.generation",str(info))
            version={"expectedRevision":digest,"expectedGeneration":info["runtimeGeneration"]}
            # An impossible condition should return an error, not kill the preview.
            timeout=await client.call_tool("visual.wait",{**version,"when":{"state":-1},"timeoutMs":100})
            require(timeout.isError and timeout.structuredContent["error"]["code"]=="preview.timeout",
                    "visual.timeout","The preview failed to return a bounded wait error")
            advanced=await client.call_tool("visual.wait",{**version,"when":{"panels":True,"camera":True}})
            still=await client.call_tool("visual.inspect",{})
            for item in (advanced,still):
                require(not item.isError,"visual.mcp",str(item.structuredContent)[:200])
                data=item.structuredContent["data"]
                png=base64.b64decode(item.content[1].data,validate=True)
                require(hashlib.sha256(png).hexdigest()==data["overlay"]["sha256"],
                        "visual.png","MCP returned a mismatched image")
            require(advanced.structuredContent["data"]["frame"]==data["frame"] and
                    any(c["owner"]=="classic.voice" and c["hit"] for c in data["visual"]["controls"]),
                    "visual.inspect","Failed to inspect a committed control on the same presentation")
            atomic(opts.out/"mcp.json",dict(info=info,timeout=timeout.structuredContent,observation=data))


def layout(opts):
    records={}
    proof=read(opts.layout/"layout.json")["proof"]
    generations=opts.layout/"manager/generations"
    for root in generations.glob("candidate-*"):
        plan=read(root/"plan.json")
        voice=plan["lock"]["packages"].get("classic.voice")
        if not voice or voice["version"] not in proof:
            continue
        version=voice["version"]
        digest=plan["lockSha256"]
        if digest!=proof[version]["lock"]:
            continue
        folder=opts.out/version
        folder.mkdir()
        slot=opts.layout/version/"checkpoint/0.dat"
        player=Player(folder,opts.exe,opts.data,slot)
        try:
            state=player.start(dict(root=str(root),digest=digest))
            require(not state.get("engineFailures"),"layout.host","Hook failure during initial presentation")
            live=observe(player,folder,True,{"when":{"ready":True,"panels":True,"hud":True,"camera":True}})
            same=observe(player,folder,False,{"x":741,"y":82})
            require(live["frame"]==same["frame"] and live["visual"]==same["visual"],
                    "visual.read","Inspection changed the paused frame")
            require(live["scene"]["state"]==1 and live["scene"]["world"]=="M01","layout.scene",str(live["scene"]))
            view=live["visual"]
            controls={c["id"]:c for c in view["controls"] if c["owner"]=="classic.voice"}
            require(set(controls)=={"louder","quieter","reset"} and all(c["hit"] for c in controls.values()),
                    "layout.controls","Expected all three panel actions to own their hit regions")
            require(any(r["name"]=="BtnSystem" for r in view["regions"]),"layout.hud","Missing measured portrait HUD")
            overlaps={key:[r["name"] for r in c["overlap"]] for key,c in controls.items()}
            records[version]=dict(frame=live["frame"],scene=live["scene"],overlay=live["overlay"],
                                  lock=digest,overlap=overlaps,placement=live["placement"],point=same["point"],
                                  display=player.check_display())
            atomic(opts.out/"layout.json",records)
            player.verify_inputs()
            print(version,overlaps,flush=True)
        finally:
            player.close()
    require(set(records)=={"1.0.0","1.0.1"},"layout.generations","Missing known immutable test installations")
    old=records["1.0.0"]; new=records["1.0.1"]
    require("BtnSystem" in old["overlap"]["reset"] and not any(new["overlap"].values()),
            "layout.overlap","Expected measured portrait conflict in old layout only",before=old,after=new)
    require(old["point"]["controls"] and not new["point"]["controls"],"layout.point","Control did not move")
    return records


def flight(opts):
    cases=read(opts.mix/"report.json")["cases"]
    results={}
    for name in ("set0","base"):
        folder=opts.out/name
        candidate=cases[name]
        player=MapSession(folder,opts,candidate)
        try:
            status=player.send("status")
            require(status["lockSha256"]==candidate["digest"],"flight.lock",name)
            frames={}
            for key,when in [
                ("departure",dict(ready=True,world="M13",camera=True)),
                ("airborne",dict(state=11,map=True,flying=True,waiting=True,destination=18)),
                ("arrival",dict(state=1,ready=True,world="Q04",name="Q04C",camera=True,map=False))]:
                result=observe(player,folder,True,{"when":when,"timeoutMs":60000})
                frames[key]=dict(frame=result["frame"],scene=result["scene"],overlay=result["overlay"],
                                 camera=result["visual"]["camera"],actor=result["visual"].get("actor"),
                                 unavailable=result["unavailable"])
                print(name,key,result["frame"],result["scene"],flush=True)
            status=player.send("status")
            require(status["lockSha256"]==candidate["digest"] and not status.get("engineFailures"),
                    "flight.hooks","Unexpected lock change or failed engine hooks")
            results[name]=dict(frames=frames,hits=status.get("engineHits",{}),lock=candidate["digest"],
                         duration=frames["arrival"]["frame"]-frames["airborne"]["frame"],display=player.check_display())
            atomic(opts.out/"flight.json",results)
        finally:
            player.close()
        check(player.root)
    for key in ("2305f8783259daff","82cf429930818526","9c46416e04716c7b","32cb711bf681e01a"):
        require(any(key in k and v["count"]>0 for k,v in results["set0"]["hits"].items()),
                "flight.unhit",key)
    require(0<results["set0"]["duration"]<results["base"]["duration"],"flight.timing","No travel speedup")
    camera=[r["frames"]["departure"]["camera"] for r in results.values()]
    require(camera[0]["window"]!=camera[1]["window"] and camera[0]["eye"]!=camera[1]["eye"],
            "camera.effect","Expected an actual eye and projection change")
    return results


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("exe","data","out","layout","mix","slot"):
        parser.add_argument("--"+key,type=Path,required=True)
    parser.add_argument("--case",choices=["all","layout","flight","mcp"],default="all")
    opts=parser.parse_args()
    opts.out.mkdir(parents=True,exist_ok=False)
    if opts.case=="mcp":
        import asyncio
        asyncio.run(installed_mcp(opts))
    if opts.case in {"all","layout"}:
        layout(opts)
    if opts.case in {"all","flight"}:
        flight(opts)
    print("PASS",opts.out)
