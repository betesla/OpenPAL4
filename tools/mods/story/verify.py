"""Exercise cold save/resume, missing mods, committed reentry and private transfers."""
import argparse
import json
from pathlib import Path
import re
import sys

from voyage import launch, HERE
from transfer import transfer,digest

sys.path.insert(0,str(HERE.parent/"world"))
from device import archive,sha


def prove(a):
    a.output.mkdir(parents=True,exist_ok=False)
    evidence={}
    def game(label,source,profile,until="game call 80 story 10600"):
        original=digest(source)
        folder=a.output/label
        print("replay",label,flush=True)
        requests = {"PAL4_TEST_LAYER_SLOT":"21"}
        if label in ("pc", "insufficient"):
            requests["PAL4_TEST_BUY_OFFER"] = "1"
        receipt=launch(a.exe,a.data,source,a.packages/profile,folder,until,240,env_extra=requests)
        assert digest(source)==original
        log=(folder/"logs/runtime.log").read_text("utf-8",errors="replace")
        assert "fatal=" not in log
        evidence[label]=dict(input=original,pid=receipt["pid"],display=receipt["display"],
            observed=[line for line in log.splitlines() if line.startswith(("layer ","SAVE_LAYER_"))])
        (a.output/"evidence.json").write_text(json.dumps(evidence,ensure_ascii=False,indent=2),encoding="utf-8")
        return log,folder/"private/save"
    log,saves=game("pc",a.slot,"pc")
    assert "base=1000 money=800" in log and 'item="demo.blade/sword" attack=50' in log
    assert "layer battle result=1" in log and log.count("granted=1")==1
    assert "layer checkpoint=handoff committed=1" in log and "layer base story=10600 money=1000" in log
    assert "leader=1002" in log and "returnBase room=M01/1 leader=1001" in log
    dialogue=archive((saves/"21.dat").read_bytes())
    won=archive((saves/"22.dat").read_bytes())
    assert dialogue["base"]==won["base"] and dialogue["layers"]!=won["layers"]
    assert all(name in won["layers"] for name in (b"demo.blade",b"demo.trial",b"demo.wardrobe"))
    log,resumed=game("resume",saves/"21.dat","pc")
    assert "resume=1" in log and log.count("granted=1")==1 and "base=1000 money=800" in log
    assert archive((resumed/"22.dat").read_bytes())["layers"]==won["layers"]
    other=transfer(a.launcher,saves/"22.dat",a.output/"device")
    log,_=game("reduced",other,"mobile")
    assert "layer base story=10600 money=1000" in log and "layer appearance=" in log
    assert "layer request=" not in log and "layer shop " not in log and "layer gift" not in log
    assert all(f"package={name} reason=missing" in log for name in ("demo.trial","demo.blade"))
    returned=transfer(a.launcher,other,a.output/"return")
    assert archive(returned.read_bytes())["layers"]==won["layers"]
    for i in range(2):
        log,_=game(f"reinstall{i}",returned,"pc")
        assert "completed=1 replayed=0" in log and "granted=" not in log and "request=battle" not in log
        assert "base=1000 money=800" in log and "attack=50" in log
        gift=re.search(r"layer gift item=(\d+) base=(\d+) visible=(\d+)",log)
        assert gift and int(gift[2])+1==int(gift[3])
    log,_=game("insufficient",a.poor,"pc","layer story armed")
    assert "base=60 money=60 item=null attack=0" in log
    assert len({row["pid"] for row in evidence.values()})==len(evidence)
    print(json.dumps(dict(verified=True,processes=len(evidence),base=sha(won["base"]),layers=sha(won["layers"]))))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for flag in ("exe","launcher","data","slot","poor","packages","output"):
        p.add_argument("--"+flag,type=Path,required=True)
    prove(p.parse_args())
