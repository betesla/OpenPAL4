"""Check the actual signature/lock and guest choices before using a private VK preview."""
import argparse
import json
from pathlib import Path
import subprocess

OWNER="local.feastlive"


def check(ok,detail):
    if not ok:
        raise RuntimeError(detail)


def verify(host,root):
    lib,trust,path=root/"library",root/"trust.json",root/"profile.json"
    plan=json.loads(subprocess.check_output([host,"plan",lib,trust,path]))
    check(plan["ok"],plan)
    data=plan["data"]
    lock=data["lock"]
    check(lock["resources"]["economy/venue/"+OWNER]==OWNER,"wallet")
    check(lock["resources"]["scene/banquet"]==OWNER,"template")
    tracks=json.loads((root/"source.json").read_bytes())["tracks"]
    check(len(tracks)==5,"cast")
    for row in tracks:
        prefix="vfs/scene-assets/"+OWNER+"/"+row["model"].lower()+"/"
        check(all(lock["resources"][prefix+k]==OWNER for k in ("model.dff","clips/dance.anm")),"asset")
    check(not any(name.startswith("actors/") for name in lock["resources"]),"stock override")
    with subprocess.Popen([host,"session",lib,trust],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
        def send(op,**args):
            proc.stdin.write(json.dumps(dict(op=op,**args)).encode()+b"\n")
            proc.stdin.flush()
            result=json.loads(proc.stdout.readline())
            check(result["ok"],result)
            return result["data"]
        try:
            check(json.loads(proc.stdout.readline())["data"]["protocol"]==1,"host")
            send("activate",request="venue",lock=lock,profile=json.loads(path.read_bytes()))
            for n,mask in [(1,2),(3,13),(5,31),(6,-1)]:
                response=send("ui.action",owner=OWNER,handler="venue_cast",value=n)
                check(response["result"]==mask,response)
            send("activate",request="off",profile=dict(base="pal4.base",enabled=[]))
        finally:
            proc.stdin.close()
    check(proc.returncode==0,"host exit")
    (root/"lock.json").write_text(json.dumps(lock,ensure_ascii=False),"utf8")
    (root/"verified.json").write_text(json.dumps(dict(lock=data["lockSha256"],masks=[2,13,31],
        gameplayTested=False)),"utf8")
    print("PASS",root,data["lockSha256"])


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--host",required=True,type=Path)
    p.add_argument("--root",required=True,type=Path)
    args=p.parse_args()
    for name in ("test","broken","manual","audio"):
        verify(args.host,args.root/name)
