"""0.1.6 author script -> VK 0.2.2. No model, audio or game save re-encoding."""
from copy import deepcopy
import hashlib
import json
import re

TRIAL = "story/nodes/trial"
CONTENT = "story/content/trial"
FORTUNE = "story/nodes/fortune"
PIN = {
    TRIAL:"359fbe1ad4d99267eeea5d775f63c53a0ac34df4cee2ff0531f8e8c855633390",
    CONTENT:"35c744477a4044ddd024ca2076c9379ee72dd57afaba393920bbf6754f63ab02",
    FORTUNE:"3e3658396d57c68cb737442a02130979a1937ae1afd112cf402bafbcdf52a4d5",
}
# Measured in the original signed two-namespace recovery DAT, not the
# package digest. Includes the exact room and battle dependencies.
OLD_FLOW = "728ebe3ad78fd218632643fb3284512453b50b5ecef008b2bc7ecc54cf637dac"
ENTRY_TEXT = ("从须臾幻境酒关结算前开始。带齐 99 坛，在池沿面向仙翁按互动；"
              "或倒计时结束后打赢酒仙翁。天河单挑神女，胜后直接进财关。"
              "中途恢复请重新触发同一酒关结算；本作没有识破选项。")


def need(ok, why):
    if not ok:
        raise ValueError(why)


def compact(value):
    return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":"), allow_nan=False).encode("utf8")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def flow(node, content):
    """Only the pinned data shapes here; not a general replacement for FlowHash."""
    logic = deepcopy(node)
    logic.pop("migrations", None)
    deps = {}
    for step in logic["steps"]:
        kind = step["op"]
        if kind == "dialogue":
            for name in ("text", "voice", "portrait", "left", "speaker"):
                step.pop(name, None)
        if kind == "wait":
            step.pop("seconds")
        if kind in ("room", "battle"):
            table = content["rooms" if kind == "room" else "enemies"]
            deps[kind + "/" + step["key"]] = table[step["key"]]
    return sha(compact(dict(steps=[], logic=sha(compact(logic)), dependencies=deps)))


def expected_tableau(steps, room):
    # The normal victory path must retain the original live instance.
    # Only a cold reentry reconstructs the still-visible actors and their poses.
    state = {a["id"]:deepcopy(a) for a in room["actors"]}
    for step in steps:
        if step["op"]=="actor":
            state[step["id"]].update(step)
    visible = {name for name,row in state.items() if row.get("visible",True)}
    need(visible=={"guardian","hero"}, "unexpected post-combat cast")
    result = []
    for name in ("hero","guardian"):
        actor=state[name]
        need(actor["clip"]=="Z01" and actor["loop"] and actor.get("opacity",1)==1, "unexpected victory pose")
        result.append(dict(op="actor",id=name,visible=True,position=actor["position"],
                           yaw=actor["yaw"],clip=actor["clip"],loop=True))
    return result


def upgrade(manifest, files):
    """Replace exactly the approved node; reuse the original asset members."""
    paths=manifest["resources"]
    for key,pin in PIN.items():
        need(sha(files[paths[key]])==pin, "unrecognized signed story resource: "+key)
    node=json.loads(files[paths[TRIAL]])
    content=json.loads(files[paths[CONTENT]])
    need(flow(node,content)==OLD_FLOW, "unaligned original checkpoint")
    steps=node["steps"]
    # 0.2.1 skipped the shared setup on a successful 99-wine hand-in.
    # Both arms join immediately after the second possible wine line.
    join=steps.index(dict(op="label",name="drank"))
    need(steps[join-3].get("voice")=="dtrial_wine_003" and
         steps[join-2:join]==[dict(op="call",name="giCameraRunSingle",args=["010",True]),
                              dict(op="call",name="giSetPortrait",args=["103G",False])],
         "changed wine join")
    steps.insert(join-2,steps.pop(join))
    # Only original scene actors are publishable here. Room doubles and
    # portraits are NOT identities in the stock actor table.
    speakers={"云天河":0,"韩菱纱":1,"柳梦璃":2}
    for step in steps:
        if step["op"]=="room":break
        if step["op"]=="dialogue":
            name=step["text"].split("：",1)[0]
            if name in speakers:
                step["speaker"]={"kind":"player","slot":speakers[name],"offsetY":58}
    battle,=[step for step in steps if step["op"]=="battle"]
    need(battle["settlement"]==dict(ticket="dream_guardian",experience=3600) and
         battle["participants"]==[1001] and battle["win"]=="won","changed duel")
    battle["recoverWin"]={"from":"threshold","to":"farewell"}
    win=steps.index(dict(op="label",name="won"))
    need(steps[win-1]=={"op":"original"} and steps[win+1]["name"]=="giScriptMusicPlay",
         "unexpected victory entry")
    rebuild = expected_tableau(steps[:win], content["rooms"]["chamber"])
    steps[win:win]=[dict(op="checkpoint",name="farewell"),
                    dict(op="call",name="giFlashOutBlack",args=[1.5,True,True]),
                    dict(op="room",key="chamber"),*rebuild]
    node["checkpointSchema"]=3
    node["migrations"].append({"from":OLD_FLOW,"labels":{"threshold":"threshold"}})
    entry,=manifest["trials"]
    need(entry["id"]=="entry-12", "unexpected trial seed")
    entry["instructions"]=ENTRY_TEXT
    return {paths[TRIAL]:compact(node)}


def compare_author(node, briefing, scene):
    """Check every scripted line, matching portrait/side and numbered room shot."""
    expected=[]
    for src in (briefing,scene):
        portrait=None
        for m in re.finditer(r'^\s*gi(SetPortrait|Talk)\((.*)\);\s*$',src,re.M):
            args=json.loads("["+m[2]+"]")
            if m[1]=="SetPortrait":
                portrait=args
            else:
                need(portrait is not None,"missing author portrait")
                expected.append([args[0],*portrait])
    actual=[]
    portrait=None
    for step in node["steps"]:
        if step.get("name")=="giSetPortrait":
            portrait=step["args"]
        if step["op"]=="dialogue":
            if "portrait" in step:
                portrait=[step["portrait"].removeprefix("dream_trial_").upper(),step["left"]]
            actual.append([step["text"],*portrait])
    need(len(expected)==62 and actual==expected, "author dialogue, portrait or side mismatch")
    shots=[(shot,wait=="true") for shot,wait in
           re.findall(r'giCameraRunSingle\("([0-9]+)",\s*(true|false)\);',scene)]
    need(len(shots)==46 and shots==[(s["shot"],s["wait"]) for s in node["steps"] if s["op"]=="camera"],
         "room shot order or blocking mode changed")
    need(briefing.index("maze_var2 >= 99") < briefing.index('giCameraRunSingle("010", true);') <
         briefing.index('giSetPortrait("103G", false);',briefing.index('giCameraRunSingle("010", true);')),
         "author wine convergence changed")


def check_paths(node, walk):
    """Use the existing forward-only walker. No simulated success claim."""
    from collections import Counter
    cases=[]
    common=[dict(op="call",name="giCameraRunSingle",args=["010",True]),
            dict(op="call",name="giSetPortrait",args=["103G",False])]
    battle,=[s for s in node["steps"] if s["op"]=="battle"]
    need(battle.get("recoverWin")=={"from":"threshold","to":"farewell"}, "wrong victory continuation")
    need(node["checkpointSchema"]==3 and
         {"from":OLD_FLOW,"labels":{"threshold":"threshold"}} in node["migrations"], "missing migration")
    for count in (94,98,99,100):
        for result in ("win","loss","escape"):
            path=walk(node,count,result)
            stats=Counter(s["op"] for s in path)
            need(stats["battle"]==stats["room"]==stats["leave"]==1, "normal path leaked room or encounter")
            need([s["name"] for s in path if s["op"]=="checkpoint"]==["threshold"], "cold path on normal entry")
            need(stats["dialogue"]==(61 if result=="win" else 58), "wrong branch size")
            need((path[-1]["op"]=="resume")==(result=="win"), "win-only handoff")
            line=next(i for i,s in enumerate(path) if s.get("voice")=="dtrial_lingsha_002")
            wine="dtrial_wine_002" if count>=99 else "dtrial_wine_003"
            need([s["voice"] for s in path if s["op"]=="dialogue"][3]==wine, "wrong wine response")
            need(path[line-2:line]==common, "wrong shot or portrait after "+wine)
            need([s["speaker"]["slot"] for s in path if "speaker" in s]==[0,1,1,2,1,0], "speaker binding")
            if result=="win":
                need(stats["camera"]==46,"wrong camera count")
            cases.append({"wine":count,"result":result,"dialogue":stats["dialogue"]})
    def reenter(label):
        steps=node["steps"]
        i=steps.index(dict(op="checkpoint",name=label))
        return walk({"steps":steps[i+1:]},99,"win")
    cold=reenter("threshold")
    farewell=reenter("farewell")
    counts=Counter(s["op"] for s in cold)
    need(counts["battle"]==1 and counts["dialogue"]==53, "missing cold dream")
    end=cold.index(dict(op="label",name="won"))
    need(farewell[4:]==cold[end:], "restored farewell is different")
    need(farewell[0]["name"]=="giFlashOutBlack" and farewell[1]==dict(op="room",key="chamber")
         and [s["id"] for s in farewell[2:4]]==["hero","guardian"], "invalid room rebuild")
    need([s["shot"] for s in farewell if s["op"]=="camera"]==["012","016","012"], "farewell shots")
    need([s["voice"] for s in farewell if s["op"]=="dialogue"]==
         ["dtrial_fairy_006","dtrial_tianhe_032","dtrial_fairy_005"], "farewell dialogue")
    return cases
