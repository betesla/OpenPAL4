"""The same test runs against each native host with the same signed fixture bytes."""
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

from fixtures import check, create


def sha(data):
    return hashlib.sha256(data).hexdigest()


def write(path, value):
    path.write_text(json.dumps(value, sort_keys=True), "utf8")
    return path


def verify_invoke_cases(fixture, paths, activate, request, initial):
    variants = fixture / "invoke"
    digests = json.loads((variants / "digests.json").read_bytes())
    check(set(digests) == {"demo.a", "demo.d"}, "incomplete invoke fixture")
    results = {}

    def probe(name, value, expected, steps):
        actual = request("call", id="demo.a", function=name, value=value)
        trace = [(row["target"], row["phase"], row["handler"], row["input"], row["result"])
                 for row in actual["trace"]]
        wanted = [(f"demo.a/{target}(i32)->i32", phase, "demo.d/" + handler, x, y)
                  for target, phase, handler, x, y in steps]
        check(actual["result"] == expected and trace == wanted, (name, wanted, actual))
        return actual

    try:
        for mod, digest in digests.items():
            data = (variants / (mod + ".p4mod")).read_bytes()
            check(sha(data) == digest, "invoke bytes changed: " + mod)
            paths[mod].write_bytes(data)
        # Measure the same instrumented target with and without subscribers.
        activate("invoke-plain", dict(initial, enabled=["demo.a"]))
        probe("recurse", 5, 16, [])
        probe("nested", 2, -12, [])
        probe("power", 10, 22, [])
        activate("invoke-hooks", dict(initial, enabled=["demo.a", "demo.d"]))
        results["recursive"] = probe("recurse", 5, 7, [
            ("main::recurse", "before", "decrease", x, x-1) for x in (5, 3, 1)])
        # seed=5 is captured by both closures; the alias and ref each enter
        # their own wrapper. The body computes 10 - (21 * 3) + 5.
        results["closure"] = probe("nested", 2, -48, [
            ("main::nested", "before", "boost", 2, 5),
            ("main::nested.arrow", "before", "boost", 6, 9),
            ("main::nested.inner", "before", "boost", 18, 21)])
        # scale is a private Wasm leaf, not the exported twice function.
        # next(14+1) must feed scale itself, producing 15*2+4, not 14*2+1+4.
        results["wasm"] = probe("power", 10, 34, [
            ("math::scale", "before", "boost", 11, 14),
            ("math::scale", "around", "wrap", 14, 34)])
        check(results["wasm"]["trace"][1]["shortCircuit"] is False, "around bypassed scale")
        return dict(installed=digests, **results)
    finally:
        for mod in digests:
            shutil.copyfile(fixture / "library" / (mod + ".p4mod"), paths[mod])


def verify(host, out, fixture):
    prefix = []
    if os.environ.get("PAL4_MOD_QEMU") == "aarch64":
        check(host.read_bytes()[18:20] == b"\xb7\0", "not an ARM64 binary")
        prefix = ["qemu-aarch64-static", "-L", "/usr/aarch64-linux-gnu"]
    # Separate installations with opposite discovery order and different filenames.
    trust = fixture / "trust.json"
    profile = fixture / "profile.json"
    initial = json.loads(profile.read_bytes())
    library = out / "installed"
    library.mkdir()
    paths = {}
    for index, src in enumerate(sorted((fixture/"library").glob("*.p4mod"), reverse=os.name == "nt")):
        paths[src.stem] = library / f"{index}.p4mod"
        shutil.copyfile(src, paths[src.stem])
    builds = json.loads((fixture / "builds.json").read_bytes())
    hashes = {k:sha(v.read_bytes()) for k,v in paths.items()}
    check(hashes == {k:v["digest"] for k,v in builds.items()}, "installed bytes changed")
    variants = fixture / "variants"

    def cli(op, *args, failure=None):
        run = subprocess.run([*prefix, host, op, library, trust, *args], capture_output=True, timeout=30)
        answer = json.loads(run.stdout)
        if failure:
            check(run.returncode and not answer["ok"] and answer["error"]["code"] == failure, answer)
            return answer["error"]
        check(not run.returncode and answer["ok"], answer)
        return answer["data"]

    check(set(cli("catalog")) == set(paths), "directory discovery")
    lock_path = out / "profile.lock"
    plan = cli("plan", profile)
    check(plan["capabilityTable"]["effects.hitFlash"] == {"available":False,"optional":["demo.c"]},
          "capability table did not explain downgrade")
    lock = plan["lock"]
    check(lock["providers"]["demo.rules"] == ["demo.a"] and
          lock["resources"]["ui/title"] == "demo.art" and
          lock["degraded"][0]["key"] == "effects.hitFlash", "provider / overlay / degradation")
    check({v["language"] for v in plan["functions"].values()} == {"ts","wasm"}, "function registry")
    shuffled = dict(initial, enabled=initial["enabled"][::-1])
    check(cli("plan", write(out/"shuffled.json",shuffled)) == plan, "order-dependent lock")
    both = dict(initial, enabled=["demo.b","demo.c","demo.a"])
    conflict = cli("plan",write(out/"both.json",both),failure="provider.choice")
    check(cli("plan",write(out/"reversed.json",dict(both,enabled=both["enabled"][::-1])),
              failure="provider.choice") == conflict, "order-dependent conflict")
    applied = cli("apply", profile, lock_path)
    check(applied["lock"] == lock and applied["lockSha256"] == plan["lockSha256"], "plan/apply")
    check(cli("replay", profile, lock_path) == applied, "cold lock replay")
    check(cli("apply", profile, lock_path) == applied, "replace existing lock")
    prior = lock_path.read_bytes()
    check(sha(prior) == plan["lockSha256"], "on-disk lock digest")
    bad = write(out / "forged.lock",dict(lock,order=lock["order"][::-1]))
    cli("replay", profile, bad, failure="lock.mismatch")
    check(cli("plan",out/"both.json",lock_path)["lock"]["providers"] == lock["providers"],
          "discarded previous provider preference")

    report = dict(system=platform.platform(), arch="aarch64-qemu" if prefix else platform.machine(), hostSha256=sha(host.read_bytes()),
                  installed=hashes, conflict=conflict, active=applied, rejected={})
    candidate = paths["demo.d"]
    original = candidate.read_bytes()
    candidate.write_bytes((variants / "init").read_bytes())
    cli("apply", profile, lock_path, failure="GUEST_INIT")
    check(lock_path.read_bytes() == prior, "disk lock lost after failed activation")
    candidate.write_bytes(original)

    with subprocess.Popen([*prefix, host,"session",library,trust], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            check(json.loads(proc.stdout.readline())["data"]["protocol"] == 1, "handshake")
            def request(op, failure=None, **kwargs):
                proc.stdin.write(json.dumps(dict(op=op,**kwargs)).encode()+b"\n")
                proc.stdin.flush()
                line = proc.stdout.readline()
                check(line, ("host exited",proc.poll(),op))
                response = json.loads(line)
                if failure:
                    check(not response["ok"] and response["error"]["code"] == failure, (failure,response))
                    return response["error"]
                check(response["ok"],response)
                return response["data"]

            def activate(number, current=initial, failure=None, **kwargs):
                return request("activate",failure,profile=current,request=str(number),**kwargs)

            def query(expected):
                result = request("call", id="demo.c", function="query",value=10)
                check(result["result"] == expected, result)
                return result

            def tick(expected):
                result = request("call",id="demo.c",function="tick",value=0)
                check(result["result"] == expected, ("old guest restarted",result))

            check(activate(1,lock=lock) == applied, "live activation differs")
            tick(1)
            check(activate(1,shuffled) == applied, "duplicate activation")
            tick(2)
            middleware = query(33)
            check([row["result"] for row in middleware["trace"]] == [14,33,33] and
                  middleware["trace"][-1]["provider"] == "demo.a", middleware)
            check(applied["loaded"]["demo.a"] == {"modules":["js","wasm"],"result":4} and
                  applied["instances"] == 4 and applied["loaded"]["demo.art"]["modules"] == [], "VM accounting")
            report["traceA"] = middleware
            before = request("resource",key="ui/title")
            check(before["source"] == "demo.art", before)
            art = request("read",handle=before)
            request("read","handle.invalid",handle=dict(before,source="pal4.base"))
            activate(1,dict(initial,enabled=[]),"request.conflict")
            activate(2,dict(initial,enabled=["demo.b","demo.c","demo.d"]),"dependency.missing")
            activate(2,dict(initial,enabled=initial["enabled"]+["demo.b"],providers={"demo.rules":"demo.b"}),
                     "hook.provider")
            activate(2,dict(initial,settings={"demo.d":{"bonus":-1}}),"settings.invalid")
            activate(2,initial,"lock.mismatch",lock=dict(lock,format=2))
            check(request("status") == applied,"a rejected request changed the active generation")

            for name, expected in [
                ("cycle","hook.cycle"), ("signature","hook.target"), ("fingerprint","hook.fingerprint"),
                ("handler","GUEST_HANDLER"), ("init","GUEST_INIT"), ("budget","GUEST_BUDGET"),
                ("fraction","GUEST_INIT"), ("unsafe","package.path"), ("alias","package.path"),
                ("missing","resource.invalid"), ("tamper","package.signature"),
                ("duplicate","package.duplicate"), ("short","package.truncated")]:
                extra = library / "extra.p4mod"
                if name == "duplicate":
                    extra.write_bytes(original)
                elif name == "tamper":
                    candidate.write_bytes(original[:-1]+bytes([original[-1]^1]))
                elif name == "short":
                    candidate.write_bytes(original[:10])
                else:
                    candidate.write_bytes((variants / name).read_bytes())
                error = activate(2,initial,expected)
                report["rejected"][name] = error["code"]
                tick(2 + len(report["rejected"]))
                check(request("status") == applied, "failed trial replaced generation: "+name)
                check(query(33) == middleware and request("read",handle=before) == art,
                      "old code or assets not preserved: "+name)
                candidate.write_bytes(original)
                extra.unlink(missing_ok=True)

            # Retry request 2 after the failure, then replay it; only one publication.
            updated = dict(initial,settings={"demo.d":{"bonus":4}})
            live = activate(2,updated)
            check(live["generation"] == 2 and activate(2,updated) == live, live)
            tick(1)
            report["preservedGuestCalls"] = 2 + len(report["rejected"])
            query(35)
            request("read","handle.stale",handle=before)
            activate(1,initial,"request.conflict")
            disabled = activate(3,dict(initial,enabled=["demo.c","demo.a"]))
            check(disabled["generation"] == 3 and not disabled["lock"]["hooks"], disabled)
            query(22)
            restored = request("resource",key="ui/title")
            check(restored["source"] == "pal4.base" and request("read",handle=restored) != art, restored)
            report["resourceBefore"] = before
            report["resourceRestored"] = restored
            alternate = dict(initial,enabled=["demo.c","demo.b"],capabilities=["effects.hitFlash"])
            switched = activate(4,alternate)
            check(switched["loaded"]["demo.b"] == {"modules":["wasm"],"result":7} and
                  switched["lock"]["providers"]["demo.rules"] == ["demo.b"] and
                  not switched["lock"]["degraded"], switched)
            report["traceB"] = query(30)
            report["alternate"] = switched
            check(report["traceB"]["trace"][-1]["provider"] == "demo.b",report["traceB"])
            shutil.copyfile(variants/"world",library/"extra.p4mod")
            bare = activate(5,{"base":"other.world","enabled":[]})
            check(bare["instances"] == 0 and request("resource",key="ui/title")["source"] == "other.world",
                  "content-only base should not create VMs")
            report["assetOnly"] = bare
            for mod in ("demo.a","demo.b","demo.c"):
                shutil.copyfile(variants/mod,paths[mod])
            multi = activate("multi",both)
            check(multi["lock"]["providers"]["demo.rules"] == ["demo.a","demo.b"],multi)
            request("call","service.unavailable",id="demo.c",function="query",value=10)
            total = request("call",id="demo.c",function="total",value=10)
            check(total["result"] == 52 and
                  [e["provider"] for e in total["trace"]] == ["demo.a","demo.b"], total)
            report["multi"] = total
            for mod in ("demo.a","demo.b","demo.c"):
                shutil.copyfile(fixture / "library" / (mod+".p4mod"),paths[mod])
            request("stop")
            request("read","handle.stale",handle=restored)
            request("call","runtime.inactive",id="demo.c",function="query",value=10)
            check(activate(6,lock=lock)["lock"] == lock, "lock failed after unload")
            query(33)
            # Frozen S1 fixtures predate pre-body instrumentation; their
            # signatures and existing regression sequence stay unchanged.
            if (fixture / "invoke").exists():
                report["invoke"] = verify_invoke_cases(fixture, paths, activate, request, initial)
                check(activate("invoke-restore", lock=lock)["lock"] == lock, "invoke fixture leaked")
                query(33)
            proc.stdin.close()
            check(proc.wait(timeout=10) == 0, "unclean shutdown")
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    write(out / "report.json",report)
    print("Verified",report["system"],"lock",applied["lockSha256"],"directory",out)


if __name__ == "__main__":
    host, destination = (Path(x).resolve() for x in sys.argv[1:3])
    destination.mkdir(parents=True,exist_ok=True)
    # Keep the last successful receipt; never accept an old report on a new run.
    output = Path(tempfile.mkdtemp(prefix="run-",dir=destination))
    if "PAL4_MOD_FIXTURES" in os.environ:
        fixtures = Path(os.environ["PAL4_MOD_FIXTURES"]).resolve(strict=True)
    else:
        fixtures = output / "fixtures"
        create(host, fixtures, os.environ.get("PAL4_MOD_CLANG","clang"))
    verify(host, output, fixtures)
    write(destination/"latest.json",{"run":output.name})
