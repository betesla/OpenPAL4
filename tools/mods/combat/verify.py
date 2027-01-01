"""Run the original data contract, controlled same-seed hot swaps, and the engine ABI."""
import argparse
import ctypes as ct
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
BASELINE = HERE.parents[1] / "mod_s0/combat"
TARGET = "pal4.base/physical::physical.magnitude(f32)->f32"


def check(ok, detail):
    if not ok:
        raise ValueError(detail)


def trace(rows, hot, immune=False):
    """Find three settled physical attacks in one session, not three log lines."""
    hits = [r for r in rows if r["event"] == "hit"][:3]
    check(len(hits) == 3, "missing physical attacks")
    check([r["generation"] for r in hits] == ([1, 2, 3] if hot else [1, 1, 1]), "generation sequence")
    check(len({r["lock"] for r in hits}) == (3 if hot else 1), "candidate lock mismatch")
    check(len({r["action"] for r in hits}) == 3, "three targets are not three actions")
    first, last = rows.index(hits[0]), rows.index(hits[2])
    check(not any(r["event"] in ("open", "abort") for r in rows[first:last+1]), "session interrupted")
    for i, hit in enumerate(hits):
        end = next((r for r in rows[rows.index(hit)+1:] if r["event"] in ("commit", "abort", "open")), None)
        check(end and end["action"] == hit["action"] and end["event"] == "commit" and
              end["generation"] == (min(3, i+2) if hot else 1), "invalid impact boundary")
        chain = hit["trace"]
        if immune:
            check(hit["input"]["reduction"] == 1 and hit["damage"]["main"] == 0 and not chain,
                  "expected full reduction without a magnitude hook")
            continue
        check(hit["provider"] == "pal4.base" and chain[0]["target"] == TARGET and
              chain[0]["phase"] == "original" and chain[1]["target"] == "pal4.base/f32::absolute_bits(i32)->i32"
              and chain[1]["phase"] == "original", "missing TS/Wasm body")
        applied = [h for h in chain if h["handler"] == "demo.power/boost"]
        if hot and i:
            check(len(applied) == 1 and applied[0]["input"] == chain[0]["result"] and
                  applied[0]["result"] == -hit["damage"]["main"] and
                  ct.c_float(applied[0]["input"] * (120 if i == 1 else 150) / 100).value == applied[0]["result"],
                  "wrong power hook")
        else:
            check(not applied and chain[0]["result"] == -hit["damage"]["main"], "stale hook")
    if hot:
        initial = [r for r in rows[first:] if r.get("action") == hits[0]["action"]]
        check([r["event"] for r in initial] == ["hit", "rejected", "accepted", "commit"], initial)
        check(initial[1]["error"]["code"] == "replacement.choice" and
              initial[1]["error"]["field"] == "replacements." + TARGET and
              initial[1]["generation"] == initial[2]["generation"] == 1, "wrong rejection")
    return hits


def check_engine(dll, root, output, hit):
    """No scripted injection: exercise the same request file a tool would publish."""
    request = ct.CDLL(str(dll)).pal4_combat_v1
    request.argtypes = [ct.POINTER(ct.c_void_p), ct.c_char_p, ct.c_char_p, ct.POINTER(ct.c_float),
                        ct.POINTER(ct.c_float), ct.c_char_p, ct.c_size_t]
    request.restype = ct.c_int
    session = ct.c_void_p()
    private = output / "abi"
    shutil.copytree(root / "library", private / "library")
    for name in ("profile.json", "trust.json"):
        shutil.copyfile(root / name, private / name)
    options = {"root": str(private), "log": str(private / "trace.jsonl")}

    def send(op, payload=None, error=None):
        main, second = ct.c_float(), ct.c_float()
        msg = ct.create_string_buffer(4096)
        rc = request(ct.byref(session), op.encode(), json.dumps(payload).encode(),
                     ct.byref(main), ct.byref(second), msg, len(msg))
        if error:
            check(rc and error.encode() in msg.value and not session, (op, msg.value))
        else:
            check(not rc, (op, msg.value))
        return main.value, second.value

    original = hit["damage"]["main"], hit["damage"]["secondary"]
    steps = json.loads((root / "steps.json").read_bytes())

    def publish(obj):
        tmp = private / "new.json"
        tmp.write_text(json.dumps(obj), encoding="utf-8")
        tmp.replace(private / "request.json")

    send("open", options)
    try:
        send("begin")
        publish(steps[0][0])
        check(send("evaluate", hit["input"]) == original, "bad request changed old formula")
        publish(steps[0][1])
        check(send("evaluate", hit["input"]) == original, "request leaked across targets")
        send("abort")
        send("begin")
        check(send("evaluate", hit["input"]) == original, "aborted candidate visible")
        send("commit")
        send("begin")
        check(send("evaluate", hit["input"]) == (ct.c_float(original[0]*1.2).value, original[1]),
              "request not applied")
        send("commit")
    finally:
        send("close")
    (private / "library/pal4.base.p4mod").rename(private / "disabled.p4mod")
    send("open", options, "package.missing")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for key in ("actor", "root", "data", "output"):
        p.add_argument("--"+key, required=True, type=Path)
    args = p.parse_args()
    actor, root, data, output = (x.resolve() for x in (args.actor, args.root, args.data, args.output))
    output.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("PAL4_")}
    env["PAL4_MOD_ROOT"] = str(root)
    subprocess.run([sys.executable, "-B", BASELINE / "replay.py", actor, data, "--output",
                    output / "baseline", "--baseline", BASELINE / "m01.json"], env=env, check=True)
    path = output / "hits.jsonl"
    env.update(PAL4_MOD_LOG=str(path), PAL4_MOD_STEPS=str(root / "steps.json"),
               PAL4_MOD_S2_REPEAT="1", PAL4_TRACE_NORMAL_ATTACK="1")
    result = subprocess.run([actor, data], capture_output=True, env=env, timeout=180)
    (output / "actor.log").write_bytes(result.stderr)
    result.check_returncode()
    hits = trace([json.loads(s) for s in path.read_bytes().splitlines()], True)
    check(hits[0]["input"] == hits[1]["input"] == hits[2]["input"], "unequal physical inputs")
    transcript = result.stderr.decode("utf-8", "replace")
    cases = [dict(re.findall(r"(\w+)=(\S+)", row)) for row in transcript.splitlines()
             if row.startswith("s2-combat hit=")]
    check([int(row["hp_after"]) for row in cases] == [184,178,170], cases)
    for i, row in enumerate(cases):
        check(row["seed"] == "1" and row["samples"] == "9" and row["hp_before"] == "210" and
              int(row["evaluations"]) == i+1 and
              ct.c_float(float(row["main"])).value == hits[i]["damage"]["main"], row)
    check_engine(actor.with_name("pal4_combat_host.dll"), root, output, hits[0])
    for case, directory, code in [("disabled", None, b"Missing combat.physical provider"),
                                  ("removed", output / "abi", b"package.missing")]:
        negative = {k: v for k,v in env.items() if not k.upper().startswith("PAL4_")}
        if directory is not None:
            negative["PAL4_MOD_ROOT"] = str(directory)
        run = subprocess.run([actor, data], capture_output=True, env=negative, timeout=30)
        (output / (case + ".log")).write_bytes(run.stderr)
        check(run.returncode == 1 and code in run.stderr, (case,run.returncode,run.stderr[-256:]))
    (output / "receipt.json").write_text(json.dumps({"cases":cases,"hits":hits}, indent=2), "utf-8")
    print("S2 verified: same RNG and 210 HP -> 184/178/170; failed update, pin, abort, retry and removal")


if __name__ == "__main__":
    main()
