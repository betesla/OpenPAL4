"""Native selection on the existing M10 trial trigger; neither battle nor room override."""
import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from threading import Event
from package import REV, ID, TOOLS, dump, run


def build(a):
    root=a.profile
    content=root/"project/content"
    lib=root/"library"
    content.mkdir(parents=True)
    lib.mkdir()
    base="pal4.base"
    owner="demo.conversation"
    shutil.copyfile(a.base/"library/pal4.base.p4mod",lib/"pal4.base.p4mod")
    resources={"story/nodes/conversation":"content/story.json"}
    for key in ("a","b"):
        path=f"source/content/{ID}/appearance/DTR{key.upper()}.png"
        png=subprocess.check_output(["git","-C",a.repo,"show",REV+":"+path])
        (content/(key+".png")).write_bytes(png)
        resources[f"vfs/portraits/trial_{key}.png"]=f"content/{key}.png"
    node=dict(format=1,module="M10",entry="shiyi001",
              anchor=dict(op="giCameraRunSingle",occurrence=1,count=7,expected=["007",True]),
              steps=[dict(op="choice",question="要不要再问一句？",cancel=1,
                          options=[dict(text="问问缘由",to="ask"),dict(text="暂且告辞",to="leave")]),
                     dict(op="label",name="ask"),dict(op="dialogue",portrait="trial_a",left=True,text="原来你还有话要问。"),
                     dict(op="jump",to="done"),dict(op="label",name="leave"),
                     dict(op="dialogue",portrait="trial_b",left=False,text="后会有期。"),
                     dict(op="label",name="done"),dict(op="original")])
    (content/"story.json").write_bytes(dump(node))
    manifest=dict(format=1,id=owner,role="extension",version="1.0.0",hostApi="^1.0.0",resources=resources)
    (content.parent/"mod.json").write_bytes(dump(manifest))
    signed=run([sys.executable,"-B",TOOLS/"build.py",content.parent,lib/(owner+".p4mod"),"--host",a.host,"--key",a.key])
    trust={base:json.loads((a.base/"trust.json").read_bytes())[base],owner:signed["publicKey"]}
    (root/"trust.json").write_bytes(dump(trust))
    (root/"profile.json").write_bytes(dump(dict(base=base,enabled=[owner])))


def verify(a):
    root=a.profile
    state=[]
    for op in ("apply","replay"):
        result=run([a.host,op,root/"library",root/"trust.json",root/"profile.json",root/"profile.lock"])
        state.append(result["lockSha256"])
        (root/(op+".json")).write_bytes(dump(result))
    if state[0]!=state[1]:raise RuntimeError("lock changed")
    print(state[0])


def reject(a):
    """Signed variants, each in a new directory outside the active library."""
    for kind,code,needle in (("index","story.invalid","cancel index"),
                             ("branch","story.invalid","backward choice"),
                             ("portrait","story.missing","trial_missing.png"),
                             ("png","story.invalid","portrait PNG")):
        folder=a.output/kind
        shutil.copytree(a.profile/"project",folder/"project")
        lib=folder/"library"
        lib.mkdir()
        shutil.copyfile(a.profile/"library/pal4.base.p4mod",lib/"pal4.base.p4mod")
        steps=folder/"project/content/story.json"
        doc=json.loads(steps.read_bytes())
        if kind=="index":doc["steps"][0]["cancel"]=2
        if kind=="branch":doc["steps"][0]["options"][0]["to"]="unknown"
        if kind=="portrait":doc["steps"][2]["portrait"]="trial_missing"
        if kind=="png":(folder/"project/content/a.png").write_bytes(b"broken")
        steps.write_bytes(dump(doc))
        run([sys.executable,"-B",TOOLS/"build.py",folder/"project",lib/"demo.conversation.p4mod",
             "--host",a.host,"--key",a.key])
        result=subprocess.run([a.host,"apply",lib,a.profile/"trust.json",a.profile/"profile.json",
                               folder/"profile.lock"],capture_output=True)
        body=json.loads(result.stdout or result.stderr)
        if not result.returncode or body["error"]["code"]!=code or needle not in str(body):
            raise RuntimeError((kind,body.get("error")))
        print(kind,code)


def play(a):
    # Do not shadow combat/verify.py while voyage imports the test transport.
    import importlib.util
    spec=importlib.util.spec_from_file_location("conversation_verify",Path(__file__).with_name("verify.py"))
    adapter=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(adapter)
    wine=adapter.wine
    wine.check(wine.sha(a.slot)==wine.WINE,"wrong wine fixture")
    wine.check(not a.output.is_relative_to(wine.REPO),"external evidence root required")
    a.output.mkdir(parents=True,exist_ok=False)
    a.early=a.expire=a.partial=False
    a.at=(-85,-3,-70)
    a.audio="null"
    route=wine.wine_route(a)+["--test-story-choice-index",str(a.index)]
    done=Event()
    game=a.output/"game"
    end="story node exit=story/nodes/conversation mode=original"
    with ThreadPoolExecutor(max_workers=1) as pool:
        task=pool.submit(wine.press_wine_space,a,game,done)
        try:
            wine.launch(a.exe,a.data,a.slot,a.profile,game,end,timeout=a.timeout,
                        env_extra={"PAL4_PC_LIVE_WAYPOINTS":"1"},route=route)
        finally:
            done.set()
            task.result()
    log=(game/"logs/runtime.log").read_text("utf8",errors="replace")
    markers=["story choice open step=0","SelectDialog completed context=",
             f"story choice answered step=0 index={a.index} to="+("ask","leave")[a.index],
             "story portrait=trial_"+("a","b")[a.index]+" member=imagesets/modportrait/",end]
    pos=0
    for key in markers:
        wine.check(key in log[pos:],"missing "+key)
        pos=log.index(key,pos)+len(key)
    wine.check(log.count("story choice open step=")==1 and log.count("story portrait=")==1,"duplicate/incorrect branch")
    wine.check(wine.sha(a.slot)==wine.WINE,"modified input slot")
    print(markers)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action",choices=["build","verify","play","reject"])
    for arg in ("repo","base","host","profile","key","exe","data","slot","output"):
        parser.add_argument("--"+arg,type=lambda path:Path(path).resolve(),required=arg=="profile")
    parser.add_argument("--timeout",type=int,default=240)
    parser.add_argument("--index",type=int,choices=[0,1],default=0)
    args=parser.parse_args()
    {"build":build,"verify":verify,"play":play,"reject":reject}[args.action](args)
