"""Run the signed manual reducer, with synthetic event snapshots but a real VM."""
import argparse
import json
from pathlib import Path
import subprocess


def verify(host,root):
    if not __debug__:raise RuntimeError("Run without -O")
    read=lambda name:json.loads((root/name).read_bytes())
    profile=read("profile.json")
    name="example.control"
    assert profile["enabled"]==[name]
    receipts=[]
    with subprocess.Popen([host,"session",root/"library",root/"trust.json"],stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as proc:
        def op(cmd,**fields):
            proc.stdin.write(json.dumps(dict(op=cmd,**fields)).encode()+b"\n")
            proc.stdin.flush()
            result=json.loads(proc.stdout.readline())
            if not result["ok"]:raise RuntimeError(str(result)[:1000])
            return result["data"]
        def call(**opts):
            state=receipts[-1]["output"]["state"] if receipts else None
            data=dict(event="step",position=[0,0,0],axis=[0,0],air=None,state=state,dt=.02,
                      pointer=dict(x=.65,y=.55,pressed=False,held=False,dx=0,dy=0),action="",buttons=[],right=False)
            data.update(opts)
            reply=op("service.json",api="scene.control",owner=name,version="^1.0.0",handler="director",value=data)
            assert reply["provider"]==name
            receipts.append(dict(input=data,output=reply["result"]))
            return reply["result"]
        try:
            assert json.loads(proc.stdout.readline())["ok"]
            op("activate",request="control-test",profile=profile,lock=read("profile.lock"))
            press=dict(x=.54,y=.72,pressed=True,held=True,dx=0,dy=0)
            assert call(pointer=press)["pick"]==[.54,.72]
            assert "pick" not in call(pointer=press,right=True)
            call(action="mode")
            assert call(pointer=press)["face"]
            assert call(pointer=dict(press,pressed=False))["walk"]
            launch=call(action="fly")
            assert launch["takeoff"] and 0<len(launch["mesh"])<=256
            air=[0,25,7]
            assert call(air=air,axis=[1,0],buttons=["up"])["velocity"]==[185,120,0]
            assert call(air=air,buttons=["down"])["velocity"][1]<0
            assert call(air=air,action="cancel")["cancel"]
            assert call(air=air,action="fly")["land"]
            op("activate",request="off",profile={"base":"pal4.base","enabled":[]})
        finally:
            proc.stdin.close()
    assert proc.returncode==0
    (root/"director.receipts.json").write_text(json.dumps(receipts,indent=2),"utf8")
    print(name,len(receipts),"signed responses verified")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--host",type=Path,required=True)
    p.add_argument("--packages",type=Path,required=True)
    a=p.parse_args()
    verify(a.host,a.packages/"manual")
