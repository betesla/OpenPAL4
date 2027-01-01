"""Run the real M10 PC player in fresh private roots. Not run by package assembly."""
import argparse
import json
from pathlib import Path
import re
import sys


def run(a):
    sys.path.insert(0,str(a.p8_tools))
    import p8_live as live
    check=live.check
    check(not a.out.is_relative_to(live.wine.REPO) and not a.out.exists(),"need a fresh private output directory")
    source=a.slot.read_bytes()
    data=live.nonfull(source)  # validates original trial seed before making the private copy
    expected=live.vitals(data)
    a.out.mkdir(parents=True)
    seed=a.out/"seed.dat"
    seed.write_bytes(data)
    report={}
    # This is the actual combat and settlement. Stop at the synchronous post-commit
    # trace; use only that DAT as input to the next fresh player process.
    marker="story settlement owner="+live.ID+" fresh=1"
    if a.legacy_win:
        archive=a.legacy_win
    else:
        log,archive=live.play(a,"victory",a.profile,seed,marker,expected)
        check(log.count(marker)==1 and "story node battle=" in log and
              re.search(r"story isolation after=.* unchanged=1",log), "no isolated real victory")
        check(re.findall(r"story combat copy role=(\d+) hp=(\d+) mp=(\d+)",log)==
              [("1001",str(expected[0][3]),str(expected[0][4]))],"unexpected temporary party or vitals")
        check(log.count('op="room"')==1 and "story victory restore=" not in log,"unexpected normal entry")
        check("story recovery published" in log,"not a durable checkpoint")
    base,rows,_=live.directory(archive)
    check(live.vitals(base)==expected,"base HP/MP/XP changed")
    cp=rows["checkpoint"][live.TRIAL]
    check(cp["label"]=="threshold" and cp["schema"]==(2 if a.legacy_win else 3) and
          cp["story"]==61002,"unexpected checkpoint")
    receipt=rows["encounter"]["dream_guardian"]
    check(receipt==dict(node=live.TRIAL,participants=[1001],effects=dict(ticket="dream_guardian",experience=3600)),
          "wrong settlement identity")
    report["victory"]=dict(source="archived" if a.legacy_win else "observed",checkpoint=cp,
                           receipt=receipt,vitals=expected,sha256=live.wine.sha(archive))
    def check_return(text,restored):
        check(text.count("story node enter="+live.TRIAL)==1 and
              text.count("story node exit="+live.TRIAL+" mode=resume")==1 and
              text.count("story node enter=story/nodes/fortune")==1 and live.FORTUNE in text,
              "missing or duplicate original handoff")
        check(text.count('op="room"')==text.count('op="leave"')==1,"wrong private room lifetime")
        shots=re.findall(r"content room shot=(\d+)",text)
        count=text.count('op="dialogue"')
        check(shots[-3:]==["012","016","012"] and len(shots)==(3 if restored else 46) and
              count==(3 if restored else 61),"unexpected recovered or normal play-through")
        if restored:
            check(text.count("story victory restore=farewell from=threshold key="+live.TRIAL)==1 and
                  text.count("story restore=farewell key="+live.TRIAL)==1,"victory not recognized")
            for forbidden in ("story node battle=","story settlement owner=","story node result="):
                check(forbidden not in text,"replayed "+forbidden)
        else:
            check(text.count(marker)==text.count("story node result=win")==1 and "story victory restore=" not in text,
                  "altered normal cinematic")
        return dict(dialogues=count,shots=shots,target=live.FORTUNE)
    if a.control:
        stock,_=live.play(a,"disabled",a.control,archive,"game call 75 story 61003",expected)
        check("story node enter=" not in stock and "content encounter mounted" not in stock,"dormant package executed")
        report["stock"]="game call 75 story 61003"
    recovered,_=live.play(a,"recover",a.profile,archive,live.FORTUNE,expected)
    report["recover"]=check_return(recovered,True)
    if a.legacy_win:
        check("story checkpoint migrated key="+live.TRIAL+" schema=3" in recovered,"missing old victory migration")
    if a.normal:
        normal,_=live.play(a,"normal",a.profile,seed,live.FORTUNE,expected)
        report["normal"]=check_return(normal,False)
    if a.legacy:
        old,items,_=live.directory(a.legacy)
        check("encounter" not in items and items["checkpoint"][live.TRIAL]["label"]=="threshold","need a pre-victory save")
        upgraded,_=live.play(a,"legacy",a.profile,a.legacy,live.ROOM,live.vitals(old))
        check("story checkpoint migrated" in upgraded and "story restore=threshold" in upgraded and
              "story victory restore=" not in upgraded,"wrong pre-victory migration")
        report["legacy"]="threshold"
    check(source==a.slot.read_bytes() and report["victory"]["sha256"]==live.wine.sha(archive),"source changed")
    (a.out/"report.json").write_text(json.dumps(report,indent=2),encoding="utf8")
    print("PASS",*report)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("exe","data","profile","slot","out","p8-tools","legacy","control","legacy-win"):
        p.add_argument("--"+key,type=lambda path:Path(path).resolve(),required=key not in ("legacy","control","legacy-win"))
    p.add_argument("--timeout",type=int,default=900)
    p.add_argument("--audio",default="null")
    p.add_argument("--normal",action="store_true",help="Also play the uninterrupted branch to 61005")
    run(p.parse_args())
