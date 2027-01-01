"""Build two independent subscribers at one M10 literal. No C++ or CSB editing."""
from pathlib import Path
import json
import shutil
import subprocess
import sys

tools = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(tools/"ports/p6/trial"))
from package import run, dump
from choice import verify

def build(src, root, host):
    key=root/"author.pem"
    lib=root/"library"
    lib.mkdir(parents=True)
    subprocess.run(["node",tools/"sign.cjs","keygen",key],check=True,stdout=subprocess.DEVNULL)
    shutil.copyfile(src/"library/pal4.base.p4mod",lib/"pal4.base.p4mod")
    trust={"pal4.base":json.loads((src/"trust.json").read_bytes())["pal4.base"]}
    for owner in ("demo.await","demo.conversation"):
        project=root/owner
        if owner=="demo.await":
            (project/"src").mkdir(parents=True)
            (project/"content").mkdir()
            (project/"src/main.ts").write_text("""
function init():number{return 0;}
function decide(x:any):any {
    if(x.sequence===1)return {commands:[{op:"after",id:"ready",events:2}]};
    if(!x.completed.length)return {};
    return {commands:[{op:"story.resume",branch:x.completed[0]==="ready" && x.snapshot.poll===3}]};
}
""")
            manifest=dict(format=1,hostApi="^1.0.0",role="extension",version="1.0.0",id=owner,
                          requires=dict(capabilities=["vk.scope@1","vk.story.await@1","vk.story.anchor@1"]),
                          entry="src/main.ts",events={"story.await":"decide"},
                          resources={"story/nodes/pause":"content/story.json"})
            (project/"mod.json").write_bytes(dump(manifest))
            doc=dict(format=1,module="M10",entry="shiyi001",steps=[
                dict(op="await",name="approval",yes="confirmed",no="timeout",limit=4),
                dict(op="label",name="confirmed"),dict(op="wait",seconds=.1),dict(op="resume"),
                dict(op="label",name="timeout"),dict(op="original")])
        else:
            shutil.copytree(src/"project",project)
            doc=json.loads((project/"content/story.json").read_bytes())
        doc.update(mode="chain",anchor=dict(op="giCameraRunSingle",match="unique",expected=["007",True]))
        (project/"content/story.json").write_bytes(dump(doc))
        trust[owner]=run([sys.executable,"-B",tools/"build.py",project,lib/(owner+".p4mod"),
                          "--key",key,"--host",host])["publicKey"]
    (root/"profile.json").write_bytes(dump(dict(base="pal4.base",enabled=list(trust)[1:])))
    (root/"trust.json").write_bytes(dump(trust))
    from types import SimpleNamespace
    verify(SimpleNamespace(profile=root,host=host))

if __name__=="__main__":
    build(*[Path(x).resolve() for x in sys.argv[1:]])
