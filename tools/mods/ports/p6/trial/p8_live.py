"""P8 PC hidden-player routes. Distinct read-only inputs and private roots per case."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import importlib.util
import json
import re
import struct
from pathlib import Path
import sys
from threading import Event

from trial import ID
spec=importlib.util.spec_from_file_location("p8_route",Path(__file__).resolve().parents[2]/"p5/trial/verify.py")
wine=importlib.util.module_from_spec(spec)
spec.loader.exec_module(wine)
check=wine.check
sys.path.insert(0,str(wine.REPO/"game/tests/mods"))
from layer_receipts import Reader,audit

ROOM="content room shot=001"
FORTUNE="test story target reached story=61005 scene=M10/10"
TRIAL="story/nodes/trial"
SEED="fccc251227f8d93ecb2e5091bfd893b5ffb66e7b164cb389cf434271369aa529"


def values(data,key):
    field=key.encode("ascii")
    hits=[m.end() for m in re.finditer(re.escape(struct.pack("<II",1,len(field))+field),data)]
    check(len(hits)==8,"unexpected player XML shape for "+key)
    # The game stores base and current attributes as distinct records.
    return [(pos,struct.unpack_from("<i",data,pos)[0]) for pos in hits[1::2]]


def vitals(data):
    return [list(row) for row in zip(*[[v for pos,v in values(data,key)[:3]]
                 for key in ("CA_HP","CA_MP","CA_EXPERIENCE","CA_MAX_HP","CA_MAX_MP")])]


def nonfull(raw):
    check(hashlib.sha256(raw).hexdigest() in (wine.WINE,SEED),"unexpected input: use original M10/1 99 wine slot")
    data=bytearray(raw)
    for key in ("HP","MP"):
        maximum=values(raw,"CA_MAX_"+key)
        for i,(pos,old) in enumerate(values(raw,"CA_"+key)[:3]):
            check(old==maximum[i][1] and old>10,"fixture is not the reviewed full-health save")
            struct.pack_into("<i",data,pos,old-5-i)
    return bytes(data)


def directory(path,owner=ID):
    data=path.read_bytes()
    report=audit(data)
    r=Reader(data)
    r.take(8)
    for _ in range(5):r.text()
    base=bytes(r.blob(64<<20));r.blob(1<<20);r.blob(64<<10)
    rows={}
    def entry(reader):
        marker,version=reader.text(),reader.word()
        for _ in range(reader.count(64)):reader.text()
        return marker,version,bytes(reader.checked())
    for _ in range(r.count()):
        package,author=r.text(),r.text()
        kind,schema,body=entry(r)
        if package!=owner:continue
        check(author and schema==1,"bad owner/schema")
        if kind=="story-node:1":rows["checkpoint"]=json.loads(body)
        if kind=="pal4.records:1":
            inner=Reader(body);inner.take(8)
            for _ in range(inner.count()):
                space,instance=inner.text(),inner.text()
                mark,_,raw=entry(inner)
                if space in ("checkpoint","encounter") and instance=="default":
                    rows[space]=json.loads(raw)
            inner.finish()
    return base,rows,report


def play(a,name,profile,slot,stop,expected,permit_error=False):
    a.output=a.out/name
    a.output.mkdir()
    a.at,a.partial,a.early,a.expire=[-85,-3,-70],False,False,False
    a.until="fortune"
    game=a.output/"game"
    before=wine.sha(slot)
    route=wine.wine_route(a)
    a.manual_battle=name=="loss-continue"
    if a.manual_battle:
        # The native combat input benchmark exits immediately on a loss and
        # cannot observe a script's next tick. Let the enemy act without it.
        for flag in ("--test-combat-inputs","--test-combat-normal","--test-combat-speed-10x"):
            route.remove(flag)
        for flag in ("--test-combat-seed","--test-combat-input-interval"):
            index=route.index(flag)
            del route[index:index+2]
    if name=="escape":route.extend(["--test-combat-first-command",6])
    if name!="disabled":
        route[route.index("--test-stop-story")+1]=61005
        route[route.index("--test-target-scene")+1]="M10/10"
    done=Event()
    with ThreadPoolExecutor(max_workers=1) as pool:
        task=pool.submit(wine.press_wine_space,a,game,done)
        try:
            wine.launch(a.exe,a.data,slot,profile,game,stop,timeout=a.timeout,
                        env_extra={"PAL4_PC_LIVE_WAYPOINTS":"1"},route=route)
        finally:
            done.set()
            task.result()
    log=(game/"logs/runtime.log").read_text("utf8",errors="replace")
    check(before==wine.sha(slot)==wine.sha(game/"private/save/0.dat"),"private input changed")
    for text in ["story node rejected","fatal=","story recovery unavailable","NewGame stopped:"]+(
            [] if permit_error else ["story node operation failed"]):
        check(text not in log,text)
    if name!="disabled":
        for snapshot in re.findall(r"story isolation before=(.+?) key=story/nodes/trial",log):
            party=json.loads(snapshot)["party"]
            check({row[0]:row[1:] for row in party}=={i+1001:r for i,r in enumerate(expected)},"incorrect base party at entry")
        if not a.manual_battle and "story node enter="+TRIAL in log:
            check(" key="+TRIAL in log and "story isolation before=" in log,"missing input party snapshot")
    print("Observed",name,stop,flush=True)
    return log,game/"private/.resume/save/0.dat"


def run(a):
    check(not a.out.is_relative_to(wine.REPO),"choose a private output")
    source=a.slot.read_bytes()
    raw=nonfull(source)
    expected=vitals(raw)
    a.out.mkdir(parents=True,exist_ok=False)
    slot=a.out/"nonfull.dat"
    slot.write_bytes(raw)
    (a.out/"baseline.json").write_text(json.dumps(expected))
    def launch(name,stop,src=slot,profile=None,**kw):
        return play(a,name,a.profiles/(profile or name),src,stop,expected,**kw)
    def validate(path,label="threshold",owner=ID):
        base,rows,report=directory(path,owner)
        check(vitals(base)==expected,"recovery changed player vitals/experience")
        cp=rows["checkpoint"]["story/nodes/"+("trial" if owner==ID else "lobby")]
        check(cp["label"]==label and len(cp["flow"])==64,"missing logical checkpoint")
        (path.parents[3]/"audit.json").write_text(json.dumps(dict(rows=rows,report=report),indent=2))
        return cp
    if a.case=="save":
        first,path=launch("interrupt",ROOM,profile="trio")
        check("story recovery published" in first and "published=21" not in first,"not a standard DAT")
        cp=validate(path)
        second,migrated=launch("changed",ROOM,path)
        check(second.count("story restore=threshold")==1 and "story checkpoint migrated" in second,
              "changed dialogue did not resume once")
        newer=validate(migrated)
        check(cp["flow"]==newer["flow"] and cp["digest"]!=newer["digest"],"wrong compatibility rule")
        incompatible,_=launch("suspended","story checkpoint suspended key="+TRIAL,path)
        check("story restore=" not in incompatible,"resumed unsupported save")
        disabled,_=launch("disabled","game call 75 story 61003",path)
        check("story node enter=" not in disabled and "content encounter mounted" not in disabled,"dormant node ran")
        again,_=launch("enabled",ROOM,path,profile="trio")
        check(again.count("story restore=threshold")==1,"could not remount")
        if a.legacy:
            base,_,_=directory(a.legacy)
            log,_=play(a,"legacy",a.profiles/"trio",a.legacy,ROOM,vitals(base))
            check("story checkpoint migrated" in log and "story restore=threshold" in log,"legacy migration missing")
    elif a.case=="await":
        first,path=launch("pause","story wait started ticket=",profile="await")
        ticket=validate(path,"lobby","demo.lobby")["wait"]["ticket"]
        check("ticket="+str(ticket) in first,"wrong first ticket")
        log,_=launch("await","source=event result=cancel",path)
        check(f"story wait restored ticket={ticket}" in log and
              f"story await ticket={ticket} source=event result=cancel" in log,"not the original operation")
    elif a.case=="error":
        log,_=launch("error","story node exit="+TRIAL+" mode=original",permit_error=True)
        check("unknown settlement item" in log and "story settlement owner=" not in log and
              re.search(r"story isolation error=.* unchanged=1",log),"exception changed base or settled")
    else:
        name=a.case
        outcome=name if name in ("loss","escape") else "win"
        # The victory benchmark aborts on a genuine defeat before the next VM
        # tick. Verify its full before/after snapshots at the result boundary,
        # then verify the same signed scene to the exit with ordinary inputs.
        exit_marker="story node exit="+TRIAL+" mode=original"
        stop={"loss":"story node result=loss","win":FORTUNE,"escape":exit_marker}[outcome]
        log,path=launch(name,stop)
        if outcome=="loss":
            resumed,dat=launch("loss-continue",exit_marker,profile="loss")
            base,post,_=directory(dat)
            check(vitals(base)==expected and "encounter" not in post,"unexpected loss save")
            check(resumed.count("story node result=loss")==1 and "story settlement owner=" not in resumed
                  and "content room leave=" in resumed and "story node enter=story/nodes/fortune" not in resumed,
                  "loss did not return to the original script")
            check("story combat copy role=1001 hp="+str(expected[0][3])+" mp="+str(expected[0][4]) in resumed,
                  "loss replay has wrong private vitals")
        check(log.count("story node result="+outcome)==1 and
              re.search(r"story isolation after=.* unchanged=1",log),"combat leaked or wrong outcome")
        check(re.findall(r"story combat copy role=(\d+) hp=(\d+) mp=(\d+)",log)==
              [("1001",str(expected[0][3]),str(expected[0][4]))],"wrong private vitals")
        check("game call 114 story 61002" not in log and "game call 115 story 61002" not in log,"base recovery service called")
        _,rows,_=directory(path)
        if outcome=="win":
            order=["prelude","trial","afterglow","interlude","fortune"]
            check(re.findall("story node enter=story/nodes/([a-z]+)",log)==order,"missing or duplicate node")
            check(log.count('op="dialogue"')==62 and log.count("content room shot=")==46,"bad scene coverage")
            check(log.count("story settlement owner="+ID+" fresh=1")==1,"missing or replayed grant")
            check(rows["encounter"]["dream_guardian"]["effects"]["experience"]==3600,"receipt unavailable")
        else:
            check("encounter" not in rows and "story node enter=story/nodes/fortune" not in log,"failed battle earned grant")
    check(source==a.slot.read_bytes(),"source slot mutated")
    print("PASS P8",a.case)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("exe","data","profiles","slot","out","legacy"):
        p.add_argument("--"+key,type=lambda value:Path(value).resolve(),required=key!="legacy")
    p.add_argument("--case",choices=["trio","reverse","loss","escape","error","save","await"],required=True)
    p.add_argument("--timeout",type=int,default=900)
    p.add_argument("--audio",default="null")
    run(p.parse_args())
