"""Package the same battle under a TS or Wasm AI. The actual engine owns actions/effects."""
from pathlib import Path
import json
import re
import subprocess

HERE = Path(__file__).resolve().parent
OWNER = "probe.tactics"
CASES = ("snapshotTS", "snapshotWasm", "snapshotBad")


def build(case, project, write):
    (project/"content").mkdir(parents=True, exist_ok=True)
    (project/"src").mkdir(exist_ok=True)
    wasm = case == "snapshotWasm"
    entry = "src/main.c" if wasm else "src/main.ts"
    src = (HERE/("decide.c" if wasm else "decide.ts")).read_text("utf8")
    if case == "snapshotBad":
        src = src.replace('const target = s.attack[0];', 'const target = s.attack[0];\n'
                          '    if (turn === 3) return {turn,actor,command:"attack",target:actor};')
    (project/entry).write_text(src, "utf8")
    rules = dict(format=1, ai="decide", automatic=True, schedule="round", maxTurns=96,
                 effects=[dict(id="brand", name="印记", trigger="start", duration=3, hp=-1,
                               defense=-1, maxStacks=2)],
                 skills=[
                     dict(id="sigil", name="叠印", target="enemy", effectOnly=True, apply=["brand"]),
                     dict(id="erase", name="净印", target="enemy", effectOnly=True, dispel=["brand"])])
    write(project/"content/battle.json", rules)
    offer = dict(version="1.0.0", methods=["initiative", "choose", "impact", "settle"],
                 structured={"decide": dict(input="json", output="json")})
    manifest = dict(format=1, id=OWNER, role="extension", version="1.0.0", hostApi="^1.0.0",
                    provides={"battle.framework": offer}, resources={"battle/framework":"content/battle.json"},
                    requires=dict(capabilities=["vk.battle.snapshot@1", "vk.battle.effects@1"]))
    manifest["wasmSource" if wasm else "entry"] = entry
    write(project/"mod.json", manifest)


def require(ok, why):
    if not ok:
        raise ValueError(str(why)[:850])


def service(host, folder, case, read, write):
    """Verify the *signed* guest against two distinct rosters, without treating this as live battle evidence."""
    def call(op, **kw):
        proc.stdin.write(json.dumps(dict(op=op, **kw)).encode()+b"\n")
        proc.stdin.flush()
        reply = json.loads(proc.stdout.readline())
        require(reply["ok"], reply)
        return reply["data"]

    with subprocess.Popen([host, "session", folder/"library", folder/"trust.json"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        results=[]
        try:
            require(json.loads(proc.stdout.readline())["ok"], "session")
            call("activate", request="tactics", profile=read(folder/"profile.json"), lock=read(folder/"profile.lock"))
            for turn, actor, hp, state, command, target in (
                    (1, 0, 20, [], "skill", 1),
                    (2, 0, 20, [dict(stacks=1,remaining=3)], "skill", 1),
                    (3, 0, 20, [dict(stacks=2,remaining=3)], "guard", 0),
                    (4, 1, 20, [], "guard", 1),
                    (5, 0, 20, [dict(stacks=2,remaining=2)], "skill", 1),
                    (6, 0, 20, [], "attack", 2),
                    (7, 0, 5, [], "attack", 1)):
                units = [dict(enemy=False,hp=10,effects=[],name='name "hp":0}'),
                         dict(enemy=True,hp=hp,effects=state),dict(enemy=True,hp=11,effects=[])]
                frame = dict(format=1, turn=turn, actor=actor, units=units, attack=[0] if actor else [1,2])
                response = call("service.json", owner=OWNER, api="battle.framework", handler="decide",
                                version="^1.0.0", value=frame)
                if case=="snapshotBad" and turn==3:
                    command="attack"
                expected = dict(turn=turn, actor=actor, command=command, target=target)
                if command=="skill":
                    expected["skill"]="sigil" if turn<=2 else "erase"
                require(response["provider"]==OWNER and response["result"]==expected, response)
                results.append(response["result"])
        finally:
            proc.stdin.close()
        write(folder/"snapshot-service.json", results)


def verify(trace, case):
    actions = re.findall(r"battle.framework snapshot turn=(\d+) actor=(\d+) units=(\d+) handler=decide bytes=(\d+)", trace)
    require(len(actions)>=3 and all(int(n)>6 and 0<int(size)<=65536 for _,_,n,size in actions), actions)
    require(" apply.brand " in trace and " stack.brand " in trace, "no real skill application / stack")
    if case=="snapshotBad":
        require("battle.framework rollback invalid battle command or target" in trace and
                "battle.framework commit" not in trace, "bad guest action did not return native ownership")
    else:
        require(" hp.brand " in trace and " dispel.brand " in trace and
                "battle.framework rollback" not in trace and trace.count("battle.framework commit")==1,
                "missing status tick, dispel or successful handoff")
