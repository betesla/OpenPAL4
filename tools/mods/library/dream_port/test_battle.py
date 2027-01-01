"""Check the reducer with Node 24 or the signed camera provider (neither starts a player)."""
import argparse
import json
from pathlib import Path
import subprocess

from battle import upgrade_battle

PKG = "beifeng7p.first_person"


def vectors():
    def actor(slot, x, z):
        return dict(kind="battle", slot=slot, visible=True, model="alternate", role="",
                    position=[x,0,z], handle="b"+str(slot))
    actors = [actor(9,0,0),actor(23,100,120),actor(31,110,20), actor(49,0,90),actor(67,0,230)]
    common = dict(schema=1,valid=True,encounter=5,mode="select",command=9,selecting=9,selected=67,
                  roles={"9":1001,"23":1002,"31":9999}, enemyHp={"49":60,"67":80},
                  wounded=[],manual=False,heads={"9":[0,60,0],"23":[100,61,120]})
    base = dict(event="battle",actors=actors,action="",acting=9,phase=3,elapsed=1000,
                health={"9":56,"23":73,"31":61},combatTarget=67,hurt=[],state=None)
    def frame(mode="select",acting=9,target=67,dt=0,action="",**extra):
        return dict(base,acting=acting,combatTarget=target,elapsed=1000+dt,action=action,
                    combat=dict(common,mode=mode,**extra))
    yield frame(),9,67                         # selected, not nearest 49
    yield frame(action="cycle"),9,67           # cannot override targeting
    yield frame("action",23,49),23,49
    yield frame("action",67,9),23,67           # enemy is never the viewer
    yield frame("action",31,49),23,49          # guest cannot take the camera
    yield frame("command",9,None),9,[0,43,160]
    yield frame("idle",0,None,action="cycle"),23,[0,43,160]
    yield frame("select",9,23),9,23           # friendly target
    yield frame("action",9,67),9,67
    yield frame("action",67,23,dt=50,wounded=[9,23]),9,0
    yield frame("reaction",0,None,dt=265,wounded=[23]),9,0
    yield frame("action",67,9,dt=300,manual=True,wounded=[23]),9,67
    yield frame("action",67,9,dt=600,wounded=[]),9,67
    yield frame("action",67,9,dt=640,wounded=[23]),9,67
    yield frame("action",67,9,dt=2000,wounded=[9]),9,67
    yield frame("action",67,9,dt=2050,wounded=[23],heads={}),9,67
    yield frame("action",67,9,dt=2100,wounded=[]),9,67
    yield frame("action",67,9,dt=2300,wounded=[23],heads={"23":[0,61,-150]}),9,67
    yield frame("action",67,9,dt=2400,valid=False),None,None
    yield frame("action",67,9,dt=2500,encounter=7,enemyHp={"49":60,"67":0}),9,[0,43,90]
    yield frame("action",67,9,dt=2550,encounter=7,enemyHp={"49":0,"67":0}),None,None


def offline(path):
    source=upgrade_battle(path.read_text("utf8"))
    for invalid in ("",source,source.replace("function fight(","function unknown(")):
        try:
            upgrade_battle(invalid)
        except ValueError:
            continue
        raise ValueError("converter accepted unrecognized source")
    source+="\nlet prior:any=null;for(const frame of "+json.dumps([x for x,_,_ in vectors()])+"""){
        const result=director({...frame,state:prior});prior=result.state;
        console.log(JSON.stringify(result));}
    """
    output=subprocess.check_output(["node","--input-type=commonjs-typescript"],input=source.encode(),timeout=20)
    return [json.loads(row) for row in output.splitlines()]


def signed(host,root):
    library=root/("library" if (root/"library").is_dir() else "packages")
    with subprocess.Popen([host,"session",library,root/"trust.json"],stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as proc:
        def exchange(command=None):
            if command:
                proc.stdin.write(json.dumps(command).encode()+b"\n")
                proc.stdin.flush()
            response=json.loads(proc.stdout.readline())
            if not response["ok"]:
                raise ValueError(response)
            return response["data"]
        exchange()
        exchange(dict(op="activate",request="combat-camera",profile=json.loads((root/"profile.json").read_bytes()),
                      lock=json.loads((root/"profile.lock").read_bytes())))
        state=None
        outputs=[]
        for frame,_,_ in vectors():
            reply=exchange(dict(op="service.json",api="camera.provider",owner=PKG,version="^1.0.0",
                                handler="director",value=dict(frame,state=state)))
            if reply["provider"]!=PKG or reply.get("fallback"):
                raise ValueError(reply)
            outputs.append(reply["result"])
            state=outputs[-1]["state"]
        proc.stdin.close()
        if proc.wait(timeout=15):
            raise RuntimeError("session exit")
        return outputs


def check(outputs):
    for i,((frame,slot,aim),result) in enumerate(zip(vectors(),outputs,strict=True)):
        if slot is None:
            ok=result.get("yield")
        elif isinstance(aim,list):
            ok=result.get("slot")==slot and "aimSlot" not in result and result["target"]==aim
        elif not aim:
            ok=result.get("slot")==slot and "aimSlot" not in result and result["state"]["battle"]["hit"]==[100,56,120]
            if i==10:
                ok=ok and result["target"][0]>60
        else:
            ok=result.get("slot")==slot and result.get("aimSlot")==aim
        if not ok:
            raise ValueError((i,frame,slot,aim,result))
    print("PASS:",len(outputs),"battle camera vectors")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--original",type=Path,help="pre-conversion 0.5.1 src/main.ts")
    p.add_argument("--root",type=Path)
    p.add_argument("--host",type=Path)
    a=p.parse_args()
    if a.original and not a.host and not a.root:
        check(offline(a.original))
    elif a.host and a.root and not a.original:
        check(signed(a.host,a.root))
    else:
        p.error("use --original FILE or --host EXE --root SIGNED_DIR")
