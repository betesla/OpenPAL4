"""Offline SDK integration rehearsal. Never downloads the historical RW packages."""
import argparse
import json
import os
from pathlib import Path
import subprocess

from sdk_runtime import Lab, digest, load, profile, require, write


# Case numbers stay in snapshot order, not the solver's load order. The extra
# column explicitly records the part not covered by package/CPU contracts.
CROSS = {
    "X01": ("36 38 34 39 03", "presentation formation", "presentation", "F8/F10/手柄 Y 实际硬件重绑"),
    "X02": ("27 28 29 08", "presentation costume", "presentation", "飞行与菜单间长短按抢占"),
    "X03": ("02 13 14 15 44", "presentation trial", "presentation", "三路真实语音与后台设备"),
    "X04": ("01 07 09", "direction trial art", "archive", "第四章实际脚本、支线与素材"),
    "X05": ("05 10 04 06", "presentation costume dusk", "actors render inspector", "VR 双眼与实际头显"),
    "X06": ("11 10 42", "parallel presentation", "presentation", "真实出口重连、协议与远端设备"),
    "X07": ("25 23", "market blade", "trade archive", "外部图谱和材料包实机合成"),
    "X08": ("38 39 31 18", "formation presentation tactics link", "formation presentation", "实战第四人增援和焦点切换"),
    "X09": ("35 09 11 36", "presentation parallel", "presentation", "设备拍照与在线心跳"),
    "X10": ("12 10 06 33", "costume wardrobe presentation", "actors archive", "缺服装设备缩略图及读档"),
    "X11": ("16 17 04", "presentation", "presentation", "实际影片与音频设备热切换"),
    "X12": ("08 26 30", "costume direction", "actors", "跨地图机关和剧情航线"),
}
PRESET_EXAMPLES = {
    "aither.classic": "presentation art detail",
    "aither.replay": "presentation art detail costume formation market trial direction",
    "aither.favorites": "presentation art detail costume formation market trial direction blade",
}
# Exclusion scopes use the actual member IDs, never a translated display label.
SCOPES = {
    "widescreen": ("resources", "layout/root"),
    "four-party": ("providers", "formation.manager"),
    "widescreen-dream-trial": ("resources", "movie/dream"),
    "mouse-action-1": ("providers", "pointer.walk"),
    "mouse-action-2": ("providers", "camera.writer"),
    "mouse-action-3": ("providers", "pointer.drag"),
    "mouse-action-4": ("providers", "pointer.tap"),
    "mouse-action-5": ("providers", "pointer.capture"),
}


def catalog(sdk):
    source = sdk / "reference/VK-MOD目录核对快照.json"
    table = load(source)
    cases = {row["id"]:row["case"] for row in table["entries"]}
    require(len(table["entries"])==len(cases)==44 and set(cases.values())=={f"M{i:02d}" for i in range(1,45)},
            "snapshot identity drift")
    def translate(rows):
        result = {row["id"]:[cases[i] for i in row["mods"]] for row in rows}
        require(len(result)==len(rows) and all(len(ids)==len(set(ids)) for ids in result.values()), "duplicates")
        return result
    groups, packs = translate(table["conflicts"]), translate(table["presets"])
    require(set(groups)==set(SCOPES) and sorted(map(len,groups.values()))==[2]*7+[3], "conflict inventory drift")
    require(set(packs)==set(PRESET_EXAMPLES) and sorted(map(len,packs.values()))==[4,14,15], "presets drift")
    for ids in packs.values():
        require(not clashes(ids, groups), "conflicting preset")
    return source, cases, groups, packs


def clashes(ids, groups):
    return {group:[case for case in ids if case in members] for group,members in groups.items()
            if len(set(ids).intersection(members))>1}


def probe(case):
    return "matrix."+case.lower()


def make_probes(lab, cases, groups):
    files = {}
    for ref, case in cases.items():
        ident = probe(case)
        directory = lab.output / "contracts-src" / ident
        resources = {"case/"+case.lower():"content/case.json"}
        offers = {}
        for group, members in groups.items():
            if case not in members:
                continue
            field, key = SCOPES[group]
            if field=="resources":
                resources[key]="content/case.json"
            else:
                offers[key]={"version":"1.0.0"}
        write(directory / "content/case.json", {"case":case, "reference":ref, "kind":"scope-probe-not-rw"})
        write(directory / "mod.json", dict(format=1, id=ident, role="extension", version="1.0.0",
                                           hostApi="^1.0.0", resources=resources, provides=offers))
        lab.sources[ident]=directory
        files[ident]=lab.build(ident)
    return files


def select(ids, demos, groups, winner=0):
    enabled=[probe(case) for case in ids]+["demo."+key for key in demos.split()]
    config=profile(*enabled)
    if "demo.parallel" in enabled:
        # Grant the guest policy; the CLI cannot create a network session.
        config["capabilities"]=["network.session"]
    if "demo.tactics" in enabled:
        config["providers"]={"combat.physical":"demo.tactics"}
    for group, pairs in clashes(ids, groups).items():
        field,key=SCOPES[group]
        config.setdefault(field,{})[key]=probe(pairs[winner])
    return config


def reject_real(lab):
    # These failures use real author projects without synthetic packages enabled.
    key="pal4.base/physical::physical.magnitude(f32)->f32"
    failures = {
        "missingChain": (profile("demo.tactics",providers={"combat.physical":"demo.tactics"}),"provider.missing"),
        "duplicatePhysical": (profile("demo.tactics","demo.link"),"provider.choice"),
        "missingOwner": (profile("demo.b","demo.c","demo.d"),"dependency.missing"),
        "invalidPrivateHook": (profile("demo.a","demo.b","demo.c","demo.d",providers={"demo.rules":"demo.b"}),"hook.provider"),
        "gestureWithoutNetworkGrant": (profile("demo.parallel"),"capability.missing"),
        "incompleteHookOrder": (profile("demo.power","demo.cap",hookOrder={key:{"after":["demo.power/boost"]}}),"hook.order"),
        "missingForwardOverride": (profile(resources={"shader/forward":"demo.dusk"}),"resource.choice"),
        "wrongWorld": (profile("demo.trial",base="lantern.isle"),"dependency.missing"),
    }
    return {name:lab.reject(config, code) for name,(config,code) in failures.items()}


def native_contracts(lab, directory):
    if not directory:
        return {}
    samples=lab.sdk/"samples"
    work=lab.output/"native"
    work.mkdir()
    programs={
        "actors":("pal4_actor_extension_tests",[samples/"actors/demo.costume/content/actors.json"],"ActorPlayback:"),
        "presentation":("pal4_presentation_tests",[samples/"services/demo.presentation/content/services.txt",
                         work/"frames",samples/"combat/pal4.base/content/presentation.txt"],"X01 X02 X08 X09"),
        "trade":("pal4_layer_trade_tests",[],"real shop passed"),
        "archive":("pal4_layer_archive_tests",[],"Layered DAT:"),
        "inspector":("pal4_scene_inspector_tests",[],"scene-inspector: ok"),
        "render":("pal4_mod_render_tests",[samples/"render",work/"shader-cache"],"compiler contracts passed"),
        "formation":("pal4_formation_rules_tests",[],"1-4 player formation"),
    }
    results={}
    for code,(program,args,marker) in programs.items():
        binary=(directory/(program+(".exe" if os.name=="nt" else ""))).resolve(strict=True)
        proc=subprocess.run([binary,*args],capture_output=True,timeout=180,cwd=work)
        log=work/(code+".log")
        log.write_bytes(proc.stdout+b"\n"+proc.stderr)
        require(proc.returncode==0 and marker.encode() in proc.stdout,(program,proc.returncode,str(log)))
        results[code]={"binary":binary.name,"sha256":digest(binary),"log":log.name,"logSha256":digest(log)}
    return results


def verify(sdk, host, key, samples, output, contracts=None):
    lab=Lab(sdk,host,key,output)
    previous=load(samples/"selftest.json")
    require(previous["publicKey"]==lab.public and previous["projects"]==len(lab.sources), "different SDK or author")
    source,cases,groups,packs=catalog(lab.sdk)
    files={name:samples/"published"/(name+".p4mod") for name in lab.sources}
    files.update(make_probes(lab,cases,groups))
    lab.install(files,profile())
    result={"catalogSha256":digest(source),"scope":"VK signed samples + historical metadata scope probes, not RW binaries",
            "device":"未测","native":native_contracts(lab,contracts),"presets":{},"conflicts":{},"cross":{}}
    official=lab.run(profile(),publish=True)
    result["realDiagnostics"]=reject_real(lab)
    for name,ids in packs.items():
        selected=select(ids,PRESET_EXAMPLES[name],groups)
        run=lab.run(selected,publish=True)
        require(all(run["resources"]["case/"+case.lower()]["source"]==probe(case) for case in ids), name)
        result["presets"][name]={"recommendation":ids,"runtime":run,"device":"未测"}
    for name,ids in groups.items():
        field,key=SCOPES[name]
        error=lab.reject(profile(*map(probe,ids)),"provider.choice" if field=="providers" else "resource.choice")
        require(key in json.dumps(error), (name,error))
        winners={}
        for index,case in enumerate(ids):
            run=lab.run(select(ids,"",groups,index))
            actual=run[field][key]
            require(actual==[probe(case)] if field=="providers" else actual["source"]==probe(case),name)
            winners[case]=run["lock"]
        require(len(set(winners.values()))==len(ids),"selection ignored")
        result["conflicts"][name]={"members":ids,"diagnostic":error,"winnerLocks":winners,"scope":key}
    for name,(numbers,demos,tests,gap) in CROSS.items():
        ids=["M"+n for n in numbers.split()]
        config=select(ids,demos,groups)
        calls=[]
        if "demo.parallel" in config["enabled"]:
            calls=[("demo.parallel","consumeGameInput",1,0),("demo.parallel","consumeGameInput",0,1)]
        if "demo.link" in config["enabled"]:
            calls=[("demo.link","strike",3,4),("demo.link","strike",3,4),("demo.link","strike",3,5)]
        run=lab.run(config,calls)
        if name=="X06":
            require(run["providers"]["camera.writer"]==["matrix.m10"],"camera not resolved")
        if name=="X11":
            require(run["resources"]["movie/dream"]["source"]=="matrix.m16","movie not resolved")
        checks={test:("pass" if test in result["native"] else "未测") for test in tests.split()}
        result["cross"][name]={"members":ids,"runtime":run,"separateNativeContracts":checks,"device":"未测","remaining":gap}
    restored=lab.run(profile(),publish=True)
    require(restored["lock"]==official["lock"],"base did not recover")
    result["restoredLock"]=restored["lock"]
    write(lab.output/"matrix.json",result)
    return result


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("sdk","host","key","samples","output"):
        parser.add_argument("--"+key,type=Path,required=True)
    parser.add_argument("--contracts",type=Path)
    report=verify(**vars(parser.parse_args()))
    print(json.dumps({k:len(report[k]) for k in ("presets","conflicts","cross","realDiagnostics","native")}))
