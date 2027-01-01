"""Compare the same signed bytes on PC and an isolated Android CLI, not a UI test."""
import argparse
import json
import re
import subprocess
from pathlib import Path


def execute(*cmd, data=None):
    result=subprocess.run(list(map(str,cmd)),input=data,capture_output=True,timeout=240)
    if result.returncode:raise RuntimeError((result.stderr or result.stdout)[:480])
    return result.stdout.replace(b"\r\n",b"\n")


def scene_yaws(replies):
    # scene_timeline.cpp consumes path[4] as a float. Compare only this
    # channel at its declared precision. All times, identities, state, wallet
    # data and other commands must still match exactly.
    import copy, struct
    rows=copy.deepcopy(replies)
    for reply in rows:
        data=reply.get("data",{})
        if not isinstance(data,dict) or not isinstance(data.get("result"),dict):
            continue
        for command in data["result"].get("commands",[]):
            if command["op"] not in ("scene.spawn","scene.patch"):continue
            for role in command.get("actors",[]):
                for key in role.get("path",[]):
                    key[4]=struct.unpack("<f",struct.pack("<f",key[4]))[0]
    return rows


def compare(a):
    def adb(*args,**kw):return execute(a.adb,"-s",a.serial,*args,**kw)
    if not re.fullmatch(r"emulator-\d+",a.serial) or adb("emu","avd","name").splitlines()[0].decode()!=a.avd:
        raise RuntimeError("Not the requested private emulator")
    tmp=adb("shell","mktemp -d /data/local/tmp/p7-XXXXXXXX").decode().strip()
    if not re.fullmatch("/data/local/tmp/p7-[A-Za-z0-9]{8}",tmp):raise RuntimeError(tmp)
    def sh(line,data=None):
        return adb("shell","cd "+tmp+" && export LD_LIBRARY_PATH="+tmp+" && "+line,data=data)
    def push(path,dest):adb("push",path,tmp+"/"+dest)
    runs={}
    try:
        files=["pal4_mod", *["pal4_mod_"+x+"_tests" for x in ("scene_timeline","view_layers","story_dialogue","p5","story_patch")]]
        for name in files:push(a.native/name,name)
        push(a.libcxx,"libc++_shared.so")
        sh("chmod 700 "+" ".join(files))
        for folder in ("festival","trio"):
            sh("mkdir "+folder)
            for name in ("scene.json","receipts.json"):
                push(a.root/"feast"/folder/name,folder+"/"+name)
        for src,name in zip(a.csb,("M19","M01","Q01"),strict=True):push(src,name+".csb")
        push(Path(__file__).resolve().parents[2]/"story/patches","examples")
        for name in files[1:]:
            tail=" M19.csb M01.csb Q01.csb examples" if name.endswith("patch_tests") else ""
            out=sh("PAL4_DIRECTOR_REPLAY=. ./"+name+tail+" && echo passed").decode()
            if not out.rstrip().endswith("passed"):raise RuntimeError(out)
            runs[name]=out
            print(name,out[-90:],flush=True)
        profiles=["feast/signed","feast/trio","save/v1","view/v1","view/dialog","chain1","sdk/"+a.sdk]
        if a.p8:
            profiles=["feast/signed","feast/trio","save/v1","view/direct","view/tracks/walk",
                      "view/tracks/cuff","view/tracks/both","story/profiles/trio",
                      "story/profiles/reverse","story/profiles/await","sdk/"+a.sdk]
        for i,path in enumerate(profiles):
            d=a.root/path
            dest="test"+str(i)
            sh("mkdir "+dest)
            for filename in ("library","profile.json","trust.json"):push(d/filename,dest+"/"+filename)
            parts=["library","trust.json","profile.json"]
            pc=json.loads(execute(a.host,"plan",*[d/x for x in parts]))["data"]
            mobile=json.loads(sh("cd "+dest+" && ../pal4_mod apply library trust.json profile.json chosen.lock"))
            if not mobile["ok"] or mobile["data"]["lock"]!=pc["lock"]:raise RuntimeError(path)
            if path=="feast/signed":
                entries=json.loads(sh("cd "+dest+" && ../pal4_mod trial-list library trust.json profile.json chosen.lock"))["data"]
                original=json.loads(execute(a.host,"trial-list",*[d/x for x in parts],d/"profile.lock"))["data"]
                if entries!=original or len(entries["trials"])!=5:raise RuntimeError("trial list mismatch")
            requests=[dict(op="activate",profile=json.loads((d/"profile.json").read_bytes()),request="test",lock=pc["lock"])]
            if path.startswith("sdk/"):
                for owner in requests[0]["profile"]["enabled"]:
                    for close in (False,True,True):
                        requests.append(dict(op="scope.emit",owner=owner,event="story.await",scope="sdk",snapshot={},close=close))
            if path=="view/direct":
                samples=json.loads((d/"director.receipts.json").read_bytes())
                for item in samples:
                    api=item["api"]
                    provider,=pc["lock"]["providers"][api]
                    requests.append(dict(op="service.json",api=api,owner=provider,version="^1.0.0",
                                         handler="director",value=item["input"]))
            if path.startswith("feast/"):
                paid=path.endswith("signed")
                events=json.loads((a.root/"feast"/("festival" if paid else "trio")/"receipts.json").read_bytes())
                for event in events:
                    requests.append(dict(op="service.json",api="scene.director",version="^1.0.0",handler="direct",
                                         owner="local.feast" if paid else "local.trio",value=event["snapshot"]))
            wire=b"".join(json.dumps(req).encode()+b"\n" for req in requests)
            desktop=execute(a.host,"session",d/"library",d/"trust.json",data=wire)
            # Redirect a private input file to guarantee EOF on all adb versions.
            src=a.output.parent/("session-"+dest+".jsonl")
            src.write_bytes(wire)
            push(src,dest+"/session")
            android=sh("cd "+dest+" && ../pal4_mod session library trust.json < session")
            expected=list(map(json.loads,desktop.splitlines()))
            actual=list(map(json.loads,android.splitlines()))
            converted=0
            if a.p8 and path.startswith("feast/") and actual!=expected:
                converted=sum(x!=y for x,y in zip(actual,expected))
                actual,expected=scene_yaws(actual),scene_yaws(expected)
            if len(actual)!=len(requests)+1 or actual!=expected or not all(x["ok"] for x in actual):
                errors=[(i,x,y) for i,(x,y) in enumerate(zip(actual,expected)) if x!=y]
                a.output.with_name("parity-mismatch-"+dest+".json").write_text(
                    json.dumps(errors,ensure_ascii=False),encoding="utf8")
                raise RuntimeError((path,len(actual),len(expected),len(errors),[x for x in actual if not x["ok"]][:1]))
            runs[path]=dict(lock=pc["lockSha256"],events=len(requests)-1)
            if converted:
                runs[path]["nativeFloatYawResponses"]=converted
            print(path,runs[path],flush=True)
        a.output.write_text(json.dumps(runs,indent=2),encoding="utf8")
    finally:
        adb("shell","rm -r -- "+tmp)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("host","native","adb","root","libcxx","output"):
        p.add_argument("--"+key,type=Path,required=True)
    for key in ("serial","avd"):p.add_argument("--"+key,required=True)
    p.add_argument("--p8",action="store_true")
    p.add_argument("--sdk",default="test3",help="subdirectory under sdk with the signed TS/Wasm pair")
    p.add_argument("--csb",nargs=3,type=Path,required=True)
    compare(p.parse_args())
