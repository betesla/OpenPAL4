"""Compose independently tested local port profiles in the real manager and host.

The input roots are explicitly trusted LAB outputs from each converter, never downloads.
An input profile cannot grant capabilities. Pass a grant separately for each capability.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

TOOLS = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(TOOLS/"manager"),str(TOOLS)]
from manager import Manager, ManagerError, atomic


def read(path):
    return json.loads(path.read_bytes())


def require(ok, *detail):
    if not ok:
        raise ValueError(detail)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream,"sha256").hexdigest()


def test_session(host, root, cases):
    commands = [dict(op="activate",request=tag,profile=read(Path(entry["root"])/"profile.json"))
                for tag,entry in cases.items()]
    commands += [dict(op="activate",request="invalid",profile=dict(base="pal4.base",enabled=["lab.absent"])),
                 dict(op="status"),dict(commands[0],request="off"),dict(commands[-1],request="on")]
    data = b"".join(json.dumps(cmd).encode()+b"\n" for cmd in commands)
    output = subprocess.check_output([host,"session",root/"library",root/"trust.json"],input=data,timeout=300)
    return verify_transcript(data,output,cases),data


def verify_transcript(data,output,cases):
    commands=[json.loads(line) for line in data.splitlines()]
    ready,*replies=[json.loads(line) for line in output.splitlines()]
    require(ready.get("data")=={"protocol":1} and len(replies)==len(commands),"truncated session")
    result=[]
    generation=0
    last=None
    for cmd,reply in zip(commands,replies):
        tag=cmd.get("request","status")
        if tag=="invalid":
            require(not reply["ok"] and reply["error"]["package"]=="lab.absent",reply)
            result.append({"case":tag,"code":reply["error"]["code"]})
            continue
        if cmd["op"]=="activate":
            last=cases[{"off":"base","on":"all"}.get(tag,tag)]
            generation+=1
        require(reply.get("ok"),tag,reply.get("error"))
        state=reply["data"]
        require(state["generation"]==generation and state["lockSha256"]==last["digest"] and
                state["lock"]==read(Path(last["root"])/"lock.json") and not state["engineFailures"],tag)
        result.append({"case":tag,"generation":generation,"lock":state["lockSha256"]})
    return result


def run(args):
    out=args.out.resolve()
    out.mkdir(parents=True,exist_ok=False)
    manager=Manager(out/"manager",args.host)
    packages={}
    profiles={}
    full=dict(base="pal4.base",enabled=[])
    profiles["base"]=dict(base=full["base"],enabled=[])
    grants=set(args.grant)
    requested=set()
    for index,source in enumerate(args.inputs):
        source=source.resolve(strict=True)
        trust=read(source/"trust.json")
        profile=read(source/"profile.json")
        require(profile["base"]==full["base"] and set(profile)<=
                {"base","enabled","capabilities","settings","providers","resources","resourceFamilies","replacements","hookOrder"},
                "unsupported profile",source)
        requested.update(profile.get("capabilities",[]))
        profiles["set"+str(index)]=profile
        for name in [profile["base"],*profile["enabled"]]:
            path=source/"library"/(name+".p4mod")
            require(path.resolve().parent==(source/"library").resolve() and path.is_file(),"bad package path",name)
            identity=(trust[name],digest(path))
            if name in packages:
                require(identity==packages[name][0],"different input bytes for same id",name)
                continue
            manager.trust_package(name,name,trust[name])
            packages[name]=(identity,dict(author=name,id=name,path=path,sha256=identity[1],store=source/"store"))
            if name!=full["base"]:
                full["enabled"].append(name)
        for prop in ("providers","resources","resourceFamilies","settings","replacements","hookOrder"):
            for k,v in profile.get(prop,{}).items():
                group=full.setdefault(prop,{})
                require(k not in group or group[k]==v,"explicit selections disagree",prop,k)
                group[k]=v
    require(requested==grants,"test grants must match explicit requests",requested,grants)
    if requested:
        full["capabilities"]=sorted(grants)
    manager.install_batch([row for _,row in packages.values()],approved_authors=list(packages))
    require(manager.status()["planned"] is None,"install enabled a port")
    cases={}
    def activate(tag,profile):
        candidate=manager.preview(profile)
        selected=manager.activate(candidate)
        plan=candidate["plan"]
        require(set(plan["lock"]["packages"])=={profile["base"],*profile["enabled"]},"wrong selection",tag)
        cases[tag]=dict(root=candidate["root"],digest=selected["lockSha256"],enabled=profile["enabled"])
        print(tag,selected["lockSha256"],flush=True)
    for tag,profile in profiles.items():
        activate(tag,profile)
    conflict=None
    if args.disable_on_conflict:
        before=manager.status()
        try:
            manager.preview(full)
        except ManagerError as exc:
            cause=exc.diagnostic["cause"]
            require(cause["code"]=="resource.choice" and manager.status()==before,cause)
            loser=args.disable_on_conflict
            choices=cause["details"]["candidates"]
            require(loser in choices,"selection not offered",loser,choices)
            resources={}
            for entry in cases.values():
                for key,name in read(Path(entry["root"])/"lock.json")["resources"].items():
                    if name in choices:
                        resources.setdefault(key,set()).add(name)
            shared=sorted(k for k,names in resources.items() if len(names)>1)
            conflict=dict(rejected=cause,disabled=loser,overlap=shared,unchanged=True)
            atomic(out/"conflict.json",conflict)
            full["enabled"].remove(loser)
        else:
            raise ValueError("no player choice requested")
    if getattr(args,"work",None):
        # Keep the comparison outfit in its own case. The final profile should
        # run only the new work and the scoped stage, without any overrides.
        profile=read(args.work/"profile.json")
        require(profile.get("resourceFamilies") and profile["base"]==full["base"],"work profile")
        for name in profile["enabled"]:
            path=args.work/"library"/(name+".p4mod")
            identity=(read(args.work/"trust.json")[name],digest(path))
            if name in packages:
                require(packages[name][0]==identity,"different release in work case",name)
                continue
            manager.trust_package(name,name,identity[0])
            entry=dict(author=name,id=name,path=path,sha256=identity[1])
            manager.install_batch([entry],approved_authors=[name])
            packages[name]=(identity,entry)
        activate("work",profile)
        require(read(Path(cases["work"]["root"])/"lock.json")==read(args.work/"lock.json"),"work lock")
    activate("all",full)
    if grants:
        before=manager.status()
        try:
            manager.preview(dict(full,capabilities=[]))
        except ManagerError as exc:
            require(exc.diagnostic["cause"]["code"]=="capability.missing" and before==manager.status(),exc.diagnostic)
        else:
            raise ValueError("active grant leaked to another candidate")
    # Session needs the union, including the package the player declined for the final profile.
    path=out/"input"
    (path/"library").mkdir(parents=True)
    for name,(_,item) in packages.items():
        shutil.copyfile(item["path"],path/"library"/(name+".p4mod"))
    atomic(path/"trust.json",{name:value[0][0] for name,value in packages.items()})
    checks,commands=test_session(args.host,path,cases)
    (out/"commands.jsonl").write_bytes(commands)
    atomic(out/"report.json",dict(cases=cases,checks=checks,signed=len(packages),
                                conflict=conflict,grants=sorted(grants)))
    print("PASS",len(packages),"packages",len(checks),"runtime replies; rollback + disable + re-enable")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out",type=Path,required=True)
    parser.add_argument("--host",type=Path,required=True)
    parser.add_argument("--grant",action="append",default=[])
    parser.add_argument("--disable-on-conflict",metavar="PACKAGE")
    parser.add_argument("--work",type=Path,help="Existing verified profile with a family decision")
    parser.add_argument("inputs",type=Path,nargs="+")
    run(parser.parse_args())
