"""Exercise signed locks, VM dispatch, player CSB/AS replay and actual M01 operation handoff."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(HERE.parent))


def check(condition, message):
    if not condition:
        raise RuntimeError(str(message))


def hash_file(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def guest(host, root):
    # The JS/Wasm service ABI is independent of the player scheduler. This only
    # verifies signed TS dispatch and receipt storage, not a real game action.
    profile = json.loads((root/"profile.json").read_bytes())
    with subprocess.Popen([host,"session",root/"library",root/"trust.json"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as p:
        def call(op, **kw):
            p.stdin.write(json.dumps(dict(op=op,**kw)).encode()+b"\n")
            p.stdin.flush()
            response = json.loads(p.stdout.readline())
            check(response["ok"], response)
            return response["data"]

        check(json.loads(p.stdout.readline())["data"]["protocol"]==1, "CLI protocol mismatch")
        active = call("activate", request="duel", profile=profile)
        owner="demo.duel.action"
        check(active["lock"]["resources"]["story/actions/duel"]==owner, "bad binding")
        for handler in ("beginDuel","cancelDuel"):
            for value in (0,1):
                result=call("ui.action", owner=owner, handler=handler, value=value)
                check(result["result"]==value,result)
        for outcome in (-2,-1,0,1,2):
            for method in ("duelFinished","lastDuel"):
                result=call("service.call",owner=owner,api="story.actions",handler=method,
                            value=outcome if method=="duelFinished" else 0)
                check(result["result"]==outcome,result)
        p.stdin.close()
        check(p.wait(timeout=10)==0,"guest shutdown failed")
    print("PASS signed guest veto / start / cancel / five outcomes",flush=True)


def planner(a):
    root=a.packages/"conflict"
    result=subprocess.run([a.host,"plan",root/"library",root/"trust.json",root/"profile.json"],
                          capture_output=True,timeout=30)
    text=(result.stdout+result.stderr).decode("utf8","replace")
    check(result.returncode and "story.invalid" in text and "argument conflict" in text
          and "classic.xuliang" in text and "test.conflict" in text,text[:800])
    print("PASS conflicting owners refused",flush=True)


def replay(a):
    for label, expected in (("base",0),("merged",3),("pacing",1),("drift",-1),("base",0)):
        root=a.packages/label
        env={k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_","VK_","SDL_"))}
        env.update(PAL4_MOD_ROOT=str(root))
        result=subprocess.run([a.exe,"--replay-story-rules",a.data],capture_output=True,
                              cwd=REPO,env=env,timeout=a.timeout)
        if expected<0:
            check(result.returncode and b"original value drift" in result.stderr, result.stderr[:800])
            print("PASS signed stale baseline rejected",flush=True)
            continue
        check(result.returncode==0,result.stderr[:800])
        report=json.loads(result.stdout)
        check(report["baselineEqual"] and report["patchDocuments"]==expected and
              report["changed"]==bool(expected), label)
        check({s["module"] for s in report["segments"]}=={"M01","Q01"}, "missing original scene section")
        for segment in report["segments"]:
            quiz=segment["module"]=="Q01"
            target=(.75 if quiz else .2) if expected else (1.0 if quiz else .3)
            delays=[b["activeDelays"][0] for b in segment["branches"] if b["activeDelays"]]
            check(segment["sourceEqualsAS"] and segment["selectedCsbEqualsAS"] and
                  delays==[target]*(8 if quiz else 1),(segment["module"],delays))
        print("PASS player replay",label,"patches",expected,"M01 / Q01",flush=True)


def live(a,cancel):
    from voyage import launch
    check(not a.output.is_relative_to(REPO), "use a fresh private test directory")
    out=a.output/("cancel" if cancel else "battle")
    original=hash_file(a.slot)
    outcome=-1 if cancel else 1
    receipt="story receipt="+str(outcome)
    launch(a.exe,a.data,a.slot,a.packages/"duel",out,receipt,timeout=a.timeout,
           env_extra={"PAL4_TEST_STORY_ACTION":"story/actions/duel"+(":cancel" if cancel else "")})
    check(original==hash_file(a.slot)==hash_file(out/"private/save/0.dat"), "input save modified")
    trace=(out/"logs/runtime.log").read_text("utf8",errors="replace")
    for token in ("layer base story=10600", "story test start=1", "story dispatch=story/actions/duel ticket=1 kind=0",
                  "story action=story/actions/duel owner=demo.duel.action result="+str(outcome), receipt):
        check(trace.count(token)==1,token)
    check("story action failed" not in trace and "story receipt rejected" not in trace, str(out))
    if cancel:
        check("story test cancel=1" in trace and "ticket=2 kind=" not in trace and
              "story combat monster=" not in trace,"cancellation failed")
    else:
        pos=-1
        for token in ("ticket=2 kind=1","ticket=3 kind=2","story combat monster=2501 party=[1002]",
                      "story combat result=1 sequence=","story restored party=[] limit=3","ticket=4 kind=1",receipt):
            pos=trace.index(token,pos+1)
    print("PASS player M01",out.name,receipt,flush=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for option in ("packages","host","data","exe","slot","output"):
        p.add_argument("--"+option,type=lambda v:Path(v).resolve(),required=option=="packages")
    p.add_argument("--timeout",type=int,default=240)
    p.add_argument("--mode",choices=("guest","plan","replay","cancel","battle","all"),default="all")
    a=p.parse_args()
    required={"guest":["host"], "plan":["host"], "replay":["exe","data"],
              "cancel":["exe","data","slot","output"], "battle":["exe","data","slot","output"]}
    modes=required.keys() if a.mode=="all" else [a.mode]
    for mode in modes:
        for flag in required[mode]:
            if getattr(a,flag) is None:
                p.error("--"+flag+" required for "+mode)
        if mode=="guest": guest(a.host,a.packages/"duel")
        elif mode=="plan": planner(a)
        elif mode=="replay": replay(a)
        else: live(a,mode=="cancel")
