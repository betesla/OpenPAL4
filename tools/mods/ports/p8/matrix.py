"""Exercise an unmodified signed set with independent camera, rig and pose tracks."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[4]


def command(host, op, root, *args, unavailable=False):
    run = subprocess.run([host,op,root/"library",root/"trust.json",root/"profile.json",*args],
                         capture_output=True,timeout=90)
    reply = json.loads(run.stdout)
    if unavailable:
        if not run.returncode or reply.get("error",{}).get("code") != "capability.missing":
            raise RuntimeError("expected a capability diagnostic, got " + str(reply)[:300])
        return reply["error"]
    if run.returncode or not reply.get("ok"):
        raise RuntimeError(str(reply)[:400])
    return reply["data"]


def read(path):
    return json.loads(path.read_bytes())


def write(path, value):
    path.write_text(json.dumps(value,ensure_ascii=False,sort_keys=True,indent=2),encoding="utf8")


def main(a):
    if (a.out.exists() or a.out.is_relative_to(ROOT) or a.out.is_relative_to(a.source)
            or a.out.is_relative_to(a.tracks) or a.out.parent!=a.source.parent):
        raise ValueError("use a fresh external profile next to the signed profile and shared store")
    before = command(a.host,"plan",a.source)["lock"]
    report = {}
    if a.older:
        report["oldHostFailure"] = command(a.older,"plan",a.source,unavailable=True)
    if a.legacy:
        old = command(a.host,"plan",a.legacy)["lock"]
        if read(a.legacy/"profile.lock")!=old:
            raise RuntimeError("legacy locks drifted")
        report["legacy"] = hashlib.sha256((a.legacy/"profile.lock").read_bytes()).hexdigest()
    extras = ["tracks.shake","tracks.cuff","tracks.streamer","tracks.gesture"]
    trust = read(a.source/"trust.json")
    profile = read(a.source/"profile.json")
    others = read(a.tracks/"trust.json")
    lib = a.out/"library"
    shutil.copytree(a.source/"library",lib)
    for owner in extras:
        if owner in trust:
            raise ValueError("unexpected existing provider " + owner)
        trust[owner]=others[owner]
        profile["enabled"].append(owner)
        shutil.copyfile(a.tracks/"library"/(owner+".p4mod"),lib/(owner+".p4mod"))
    write(a.out/"trust.json",trust)
    write(a.out/"profile.json",profile)
    lock=a.out/"profile.lock"
    state=command(a.host,"apply",a.out,lock)
    replay=command(a.host,"replay",a.out,lock)
    plan=read(lock)
    if replay["lockSha256"]!=state["lockSha256"]:
        raise RuntimeError("replay lock drift")
    if (not set(extras).issubset(plan["resources"].values()) or
            any(plan["resources"][k]!=v for k,v in before["resources"].items()) or
            any(plan["packages"][k]!=v for k,v in before["packages"].items())):
        raise RuntimeError("track overlay changed original ownership")
    write(a.out/"apply.json",state)
    report.update(lock=state["lockSha256"],extra=extras,original=len(before["resources"]),
                  selected=len(plan["resources"]))
    write(a.out/"matrix.json",report)
    print(json.dumps(report))


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("host","source","tracks","out","older","legacy"):
        parser.add_argument("--"+key,type=lambda path:Path(path).resolve(),required=key not in ("older","legacy"))
    main(parser.parse_args())
