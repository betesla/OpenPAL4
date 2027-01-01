"""Check source identity/options; opt in to real CLI plans and a signed VM session."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SPEED, CLOCK, CAMERA = "daoanlan.super_speed", "daoanlan.dialogue_speed", "beifeng7p.cinelens"
PRESETS = [125, 150, 200, 300, 400, 510, 1020]


def read(path):
    return json.loads(path.read_bytes())


def need(ok, why):
    if not ok:
        raise ValueError(why)


def source():
    registry = read(ROOT / "sources.json")["entries"]
    manifests = {k: read(ROOT / k / "mod.json") for k in (SPEED, CLOCK, CAMERA)}
    for k, m in manifests.items():
        o, r = m["origin"], registry[k]
        need(m["id"] == k == o["id"] and m["author"] == r["author"] and
             all(o[f] == r[f] for f in ("version", "author", "sha256", "sourceKey")), k)
        need(all((ROOT / k / v).is_file() for v in m["resources"].values()), k)
    speed = manifests[SPEED]["settings"]["speed"]
    need(speed["choices"] == PRESETS and speed["default"] in PRESETS, speed)
    controls = read(ROOT / SPEED / "content/panel.json")["controls"]
    need([x["value"] for x in controls if x["action"] == "speedMode"] == PRESETS, controls)
    clock = dict(s.split("=", 1) for s in (ROOT / CLOCK / "content/clock.txt").read_text().splitlines() if s)
    need(clock["textPercent"] == "400" and clock["enabledAction"] == "setReveal", clock)
    need(manifests[CLOCK]["settings"][clock["enabledSetting"]] == {"type": "bool", "default": True}, clock)
    need(clock["enabledAction"] in manifests[CLOCK]["provides"]["ui.actions"]["methods"], clock)
    reveal = read(ROOT / CLOCK / "content/panel.json")
    need(not reveal["modal"] and [(c["action"], c["value"]) for c in reveal["controls"]] ==
         [("setReveal", 0), ("setReveal", 1)], reveal)
    rects = []
    for k in (CLOCK, SPEED, "daoanlan.auto_story", "pal4plus.dialogue_volume"):
        for c in read(ROOT / k / "content/panel.json")["controls"]:
            x, y, w, h = (c[p] for p in ("x", "y", "width", "height"))
            need(0 <= x <= 800-w and 48 <= y <= 600-h and w >= 48 and h >= 40, c)
            need(not any(x < r and l < x+w and y < b and t < y+h for l,t,r,b in rects), c)
            rects.append((x,y,x+w,y+h))
    camera = read(ROOT / CAMERA / "content/director.json")
    need(camera["help"] and manifests[CAMERA]["settings"][camera["helpSetting"]] ==
         {"type":"int", "default":7, "min":0, "max":30}, camera["helpSetting"])
    need({"beifeng7p.first_person", "pal4plus.steamvr"} <= set(manifests[CAMERA]["conflicts"]), CAMERA)
    print("PASS source identity, seven presets, dialogue controls, four-panel spacing and camera bindings")
    return manifests


def signed(a, manifests):
    sys.path.insert(0, str(ROOT))
    from assemble import profile, run, save
    ids = list(manifests)
    index = read(a.dist / "index.json")["entries"]
    for k, m in manifests.items():
        need(index[k]["version"] == m["version"], "stale VK distribution: " + k)
    profile(a.host, a.base, a.dist, a.out, ids)
    cfg = read(a.out / "profile.json")
    lib, trust = a.out / "library", a.out / "trust.json"
    for package, field, cases in [(SPEED,"speed",PRESETS+[175]), (CLOCK,"enabled",[False,True,1]),
                                  (CAMERA,"help_seconds",[0,1,30,31])]:
        for value in cases:
            data = {**cfg,"settings":{package:{field:value}}}
            target = a.out / f"{package}-{value}.json"
            save(target,data)
            bad = (package==SPEED and value==175) or (package==CAMERA and value==31) or (
                  package==CLOCK and type(value) is not bool)
            if bad:
                result = subprocess.run([a.host,"plan",lib,trust,target],capture_output=True,timeout=90)
                text = (result.stdout+result.stderr).decode("utf8","replace")
                need("settings.invalid" in text and field in text, (target,text[:600]))
            else:
                lock = run(a.host,"plan",lib,trust,target)["lock"]
                need(lock["settings"][package][field] == value, target)
    events = [(dict(op="activate",profile=cfg,lock=read(a.out/"profile.lock"),request="default"), {"active":True})]

    def ui(owner, handler, value, expected):
        events.append((dict(op="ui.action",owner=owner,handler=handler,value=value), {"result":expected}))

    for x in (0,1,7,0):
        ui(CLOCK,"setReveal",x,x if x in (0,1) else -1)
    for x in [*PRESETS, 175]:
        ui(SPEED,"speedMode",x,x if x in PRESETS else -1)
        rate = 1020 if x == 175 else x
        events.append((dict(op="engine.call",key="@engine/player::moveSpeed(i32)->i32",value=169900),
                       {"result":rate*1000 if rate>=510 else (169900*rate+50)//100}))
    events.append((dict(op="activate",profile={"base":cfg["base"],"enabled":[]},request="removed"), {"active":True}))
    events.append((dict(op="engine.call",key="@engine/player::moveSpeed(i32)->i32",value=100000),{"result":100000}))
    result = subprocess.run([a.host,"session",lib,trust],capture_output=True,check=True,timeout=90,
                            input="".join(json.dumps(q)+"\n" for q,_ in events).encode())
    header,*answers = map(json.loads,result.stdout.splitlines())
    need(header.get("data")=={"protocol":1} and len(answers)==len(events),"incomplete session")
    for (q,expected),result in zip(events,answers):
        need(result["ok"] and all(result["data"].get(k)==v for k,v in expected.items()),(q.get("op"),result))
    print("PASS signed plans including invalid values; UI receipts and speed hook. Not a visual acceptance.")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for flag in ("host","base","dist","out"):
        p.add_argument("--"+flag,type=Path)
    args = p.parse_args()
    manifests = source()
    if any(vars(args).values()):
        if not all(vars(args).values()):
            p.error("provide --host --base --dist --out together")
        signed(args, manifests)
