"""Run portable contracts and compare full host responses on a private Android AVD."""
import argparse
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"p9"))
from parity import compare

def calls(profile,requests):
    expected=[]
    def add(api,owner,handler,value,result):
        requests.append(dict(op="service.json",owner=owner,api=api,handler=handler,version="^1.0.0",value=value))
        expected.append(result)
    if "probe.tactics" in profile["enabled"]:
        for turn,hp,target in ((1,20,1),(6,20,2),(7,5,1)):
            units=[dict(enemy=False,hp=10,effects=[]),dict(enemy=True,hp=hp,effects=[]),dict(enemy=True,hp=11,effects=[])]
            frame=dict(format=1,turn=turn,actor=0,units=units,attack=[1,2])
            action=dict(turn=turn,actor=0,command="skill" if turn==1 else "attack",target=target)
            if turn==1:action["skill"]="sigil"
            add("battle.framework","probe.tactics","decide",frame,action)
    if "lab.merit" in profile["enabled"]:
        frame=dict(mode="native",rank=4,participants=[dict(role=1001)],enemies=[2501,2501],
                   base=dict(money=20,xp={"1001":30}),drops=[dict(item=3175,count=1)])
        add("battle.rewards","lab.merit","prize",frame,dict(experiencePct=160,moneyPct=160,items=dict(seed=2)))
        add("battle.rewards","lab.merit","prize",dict(frame,mode="managed",units=[dict(id="one")],rating=2,turns=7),
            dict(experience=6,money=7,items=dict(seed=1)))
    return expected

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("root","libcxx","adb","native","output"):
        p.add_argument("--"+name,required=True,type=Path)
    for name in ("serial","avd"):p.add_argument("--"+name,required=True)
    p.add_argument("--suite",default="release")
    a=p.parse_args()
    a.profile=None;a.runs=None
    roots={"db":"off health on clones conflict invalid","roster":"classic six snapshotTS snapshotBad snapshotWasm",
           "rules":"combined off flat rate managed spawns rollback"}
    profiles=[f"{a.suite}/{group}/{case}" for group,cases in roots.items() for case in cases.split()]
    profiles.append(a.suite+"/content")
    compare(a,suites=("database_rules","reward_rules","world_spawns","scene_timeline"),profiles=profiles,extra=calls)
