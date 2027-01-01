"""Integration with the production bridge and MCP method dispatcher, no game window."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess

from session import Session, uid, WRITES
from project import TOOLS

SOURCE = """
function init():number{return 0;}
function listen(input:any):any{
    if(input.snapshot.cancel)return {commands:[{op:"story.cancel"}]};
    if(input.snapshot.both)return {commands:[{op:"story.cancel"},{op:"story.resume",branch:false}]};
    if(input.snapshot.bad)return {state:{bad:true},commands:[{op:"after",id:"x",events:0}]};
    if(input.state.bad)throw Error("state leaked");
    if(input.sequence===1)return {state:{first:true},commands:[{op:"after",id:"go",events:1},{op:"after",id:"drop",events:1},{op:"cancel",id:"drop"}]};
    return {commands:[{op:"story.resume",branch:true}]};
}
"""


def exercise(a):
    a.workspace = a.root/"workspace"
    a.session = a.root/"session"
    a.key = a.root/"author.pem"
    owner = "lab.cue"
    folder = a.workspace/owner
    (folder/"src").mkdir(parents=True)
    subprocess.run(["node",TOOLS/"sign.cjs","keygen",a.key],check=True,stdout=subprocess.DEVNULL)
    shutil.copytree(TOOLS/"combat/pal4.base",a.workspace/"pal4.base")
    (a.workspace/"profile.json").write_text(json.dumps(dict(base="pal4.base",enabled=[owner])))
    manifest=dict(format=1,id=owner,version="1.0.0",role="extension",hostApi="^1.0.0",entry="src/main.ts",
                  events={"story.await":"listen"},requires=dict(capabilities=["vk.scope@1"]),
                  optional=dict(capabilities=["vk.unknown@1"]))
    (folder/"mod.json").write_text(json.dumps(manifest))
    (folder/"src/main.ts").write_text(SOURCE)
    s=Session(a)
    def call(method,**params):
        if method in WRITES:
            params.update(expectedRevision=s.project.revision(),expectedGeneration=s.generation)
        out=s.handle(dict(method=method,params=params,sessionId=s.id,requestId=uid()))
        if not out["ok"]: raise ValueError(out["error"])
        return out["data"]
    def emit(**snapshot):
        out=s.player.bridge.dev("scope.emit",scope="test",event="story.await",owner=owner,snapshot=snapshot)
        return out["results"][owner]
    try:
        s.launch(s.active)
        assert "vk.scope@1" in call("capabilities.inspect")
        assert s.last["lock"]["degraded"][0]["key"]=="vk.unknown@1"
        assert call("trace.explain",key="story.await")["declarations"][0]["package"]==owner
        assert emit()["sequence"]==1
        audit=call("capabilities.audit")["contracts"][owner]
        assert audit["degraded"]==["vk.unknown@1"] and not audit["missing"]
        assert "error" in emit(bad=True)
        assert "error" in emit(both=True)
        log=call("trace.inspect",owner=owner,key="story.await")
        assert [row["kind"] for row in log["records"]]==["event","scope.write"],log
        assert call("scope.inspect")["active"][0]["tickets"]==1
        assert emit()==dict(branch=True,sequence=2,completed=["go"])
        first=s.active["digest"]
        changed=call("project.check",edits={owner+"/src/main.ts":SOURCE.replace("branch:true","branch:false")})
        digest=changed["digest"]
        plan=call("reload.plan",digest=digest)
        assert changed["impact"]==plan["impact"] and plan["impact"]["boundary"]=="safe-point"
        assert plan["hot"] and plan["changed"]==[owner] and first!=digest,plan
        assert s.status()["lockSha256"]==first and emit()["sequence"]==3
        assert call("reload.apply",digest=digest)["lock"]==digest
        assert not call("scope.inspect")["active"]
        assert not call("trace.inspect")["records"]
        assert emit()["sequence"]==1 and not emit()["branch"]
        assert emit(cancel=True)["cancelled"]
        prior=s.status()
        try:
            call("project.check",edits={owner+"/mod.json":json.dumps(dict(manifest,requires=dict(capabilities=["vk.unknown@1"])))})
        except ValueError as error:
            assert "capability.missing" in str(error),str(error)
        else:raise AssertionError("unknown required contract accepted")
        assert s.status()["generation"]==prior["generation"] and not emit()["branch"]
        print("PASS signed custom workspace, optional/required, rollback, ticket, plan, apply",first,digest)
    finally:
        s.player.close()


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("root","host","bridge","clang"):
        parser.add_argument("--"+name,type=lambda s:Path(s).resolve(),required=True)
    exercise(parser.parse_args())
