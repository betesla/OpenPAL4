"""Post-migration matrix. Reuse authenticated local packages; no new signing or game logic."""
import argparse
from pathlib import Path
import shutil
from types import SimpleNamespace
from combine import read, run, require, atomic, digest


def subset(dest, source, ids):
    (dest/"library").mkdir(parents=True)
    trust=read(source/"trust.json")
    selected={}
    for name in ["pal4.base", *ids]:
        selected[name]=trust[name]
        filename=name+".p4mod"
        shutil.copyfile(source/"library"/filename,dest/"library"/filename)
    atomic(dest/"trust.json",selected)
    atomic(dest/"profile.json",dict(base="pal4.base",enabled=ids))
    return dest


def validate(mix):
    report=read(mix/"report.json")
    cases=report["cases"]
    current=read(Path(cases["all"]["root"])/"lock.json")
    resources=current["resources"]
    require(not report["conflict"] and "demo.swim" not in current["packages"], "comparison package leaked")
    require(not read(Path(cases["all"]["root"])/"profile.json").get("resourceFamilies"),
            "coexistence must not need any manual overrides")
    def keys(owner):
        return [k for k,v in resources.items() if v==owner]
    actor=[k for k,v in resources.items() if v.startswith("local.lm107_")]
    stage=keys("local.feaststage")
    require(len(actor)==122 and all(k.startswith("actors/") for k in actor),"outfit")
    require(stage and not any(k.startswith("actors/") for k in stage) and
            sum(k.endswith(".anm") and "/clips/" in k for k in stage)==5,"scoped stage")
    require(any(k.startswith("story/patch/") for k in keys("classic.xuliang"))
            and "vfs/m19.csb" not in resources and any(k.startswith("story/actions/") for k in resources),
            "whole script or missing actions")
    require(current["packages"]["classic.voice"]["version"]=="1.0.1","HUD regression")
    for name,entry in current["packages"].items():
        require(digest(mix/"input/library"/(name+".p4mod"))==entry["digest"],"changed package",name)
    atomic(mix/"combined.json",dict(signed=report["signed"],active=len(cases["all"]["enabled"]),
            plans=len(cases),responses=len(report["checks"]),actor=len(actor),stage=stage,
            story=[k for k in resources if k.startswith("story/")],lock=cases["all"]["digest"]))
    print("PASS: additive stage, outfit, semantic story, actions, HUD and camera coexist")


def main(a):
    root=a.out
    root.mkdir(parents=True)
    work=read(a.work/"result.json")
    selected=Path(work["workRoot"])
    costume=subset(root/"outfit",selected,[part["id"] for part in work["work"]["packages"]])
    if a.stage_test:
        # Same signed costume as the work test, but the stage has a private
        # exploration cue instead of the public manual trigger.
        stage=root/"stage"
        ids=read(a.stage_test/"profile.json")["enabled"]
        original=read(a.stage_test/"trust.json")
        parts=read(costume/"trust.json")
        (stage/"library").mkdir(parents=True)
        trust={}
        for name in ["pal4.base",*ids]:
            source=costume if name in parts else a.stage_test
            trust[name]=parts[name] if name in parts else original[name]
            file=name+".p4mod"
            shutil.copyfile(source/"library"/file,stage/"library"/file)
        for filename in ("stage.json","profile.json"):
            shutil.copyfile(a.stage_test/filename,stage/filename)
        atomic(stage/"trust.json",trust)
    layout=read(a.layout/"layout.json")["proof"]["1.0.1"]["lock"]
    candidates=[p for p in (a.layout/"manager/generations").glob("candidate-*")
                if read(p/"plan.json")["lockSha256"]==layout]
    require(len(candidates)==1,"choose the verified HUD generation")
    voice=subset(root/"voice",candidates[0],["classic.voice"])
    inputs=[a.ports/"view",voice,a.ports/"parallel2",a.events,costume,
            a.story/"classic",a.story/"pacing",a.story/"duel"]
    mix=root/"mix"
    run(SimpleNamespace(host=a.host,out=mix,grant=["network.session"],work=selected,inputs=inputs,
                        disable_on_conflict=None))
    validate(mix)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("host","ports","work","events","layout","story","out"):
        parser.add_argument("--"+key,type=Path,required=True)
    parser.add_argument("--stage-test",type=Path)
    main(parser.parse_args())
