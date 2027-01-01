"""MCP visual preview of an existing signed manager generation, without repackaging."""
import argparse
import json
from pathlib import Path
import threading
import uuid

from player import Player, atomic, require
from project import ProjectError
from protocol import serve, validate_id
from visual import observe

TOOLS=("session.inspect","visual.inspect","visual.wait")


class Installed:
    def __init__(self,root,player,digest):
        self.root=root
        self.player=player
        self.session=uuid.uuid4().hex
        self.digest=digest
        self.serial=threading.Lock()
        (root/"ledger").mkdir()

    def send(self,method,args):
        with self.serial:
            return self.dispatch(method,args)

    def dispatch(self,method,args):
        rid=validate_id(args.get("requestId",uuid.uuid4().hex))
        receipt=dict(sessionId=self.session,requestId=rid,projectRevision=self.digest,
                     runtimeGeneration=self.player.epoch,data={},ok=False)
        cache=self.root/"ledger"/(rid+".json")
        try:
            require(method in TOOLS,"method.unknown",method)
            if cache.exists():
                prior=json.loads(cache.read_bytes())
                require(prior["method"]==method and prior["args"]==args,"request.conflict","Request ID already used")
                return prior["reply"]
            if method=="visual.wait":
                require(args.get("expectedRevision")==self.digest and type(args.get("expectedGeneration")) is int and
                        args["expectedGeneration"]==self.player.epoch,"version.required","Inspect the session first")
            state=self.player.send("status")
            require(state["lockSha256"]==self.digest and state["paused"],"preview.identity","Unexpected active generation")
            if method=="session.inspect":
                receipt["data"]={k:state[k] for k in ("frame","scene","paused","lockSha256")}
            else:
                receipt["data"]=observe(self.player,self.root,method=="visual.wait",args)
            receipt["ok"]=True
        except ProjectError as exc:
            receipt["error"]=exc.diagnostic
        except (ValueError,OSError,KeyError) as exc:
            receipt["error"]=dict(code="preview.invalid",message=str(exc))
        if not cache.exists():
            atomic(cache,dict(method=method,args=args,reply=receipt))
        return receipt


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("exe","data","slot","candidate","output","inputs","waypoints"):
        parser.add_argument("--"+key,type=Path,required=key not in ("inputs","waypoints"))
    args=parser.parse_args()
    if bool(args.inputs)!=bool(args.waypoints):
        parser.error("--inputs and --waypoints must be supplied together")
    source=args.candidate.resolve(strict=True)
    plan=json.loads((source/"plan.json").read_bytes())
    digest=plan["lockSha256"]
    root=args.output.resolve()
    if root.is_relative_to(source):
        parser.error("Use a new private directory outside the installed generation")
    root.mkdir(parents=True,exist_ok=False)
    player=Player(root,args.exe.resolve(),args.data.resolve(),args.slot,inspection=True,
                  inputs=args.inputs,waypoints=args.waypoints)
    try:
        player.start(dict(root=str(source),digest=digest))
        serve(Installed(root,player,digest),TOOLS)
    finally:
        player.close()


if __name__=="__main__":
    main()
