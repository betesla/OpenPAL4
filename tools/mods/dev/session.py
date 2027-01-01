"""Single writer for the text project, VK preview and immutable replay receipts."""
import argparse
import json
from pathlib import Path
import time
import traceback
import uuid

from bridge_test import snapshot as physical_case
from evidence import collect, compare, now_us, snapshot, summary
from player import Player, atomic, require
from project import Project, ProjectError, TARGET, sha, structure
from protocol import METHODS, WRITES, validate_id
from engine_sdk import Surface
from iteration import propose, iterate
from headless import Headless
from impact import impact


def uid():
    return uuid.uuid4().hex


class Session:
    def __init__(self, options):
        self.id = uid()
        self.sdk = Surface(options.surface) if getattr(options,"surface",None) else None
        self.root = options.session.resolve()
        self.root.mkdir(parents=True, exist_ok=False)
        for folder in ("gui/in", "gui/out", "ledger"):
            (self.root / folder).mkdir(parents=True)
        self.project = Project(self.root, options.workspace or self.root / "workspace",
                               options.host, options.clang, options.key, self.sdk)
        self.cross_lab=None
        if getattr(options,"cross_lab",None):
            from crosscheck import Lab
            self.cross_lab=Lab(options.cross_lab,options)
            self.project.lab_pin=self.cross_lab.pin
        self.headless = bool(getattr(options,"bridge",None))
        if self.headless:
            self.player = Headless(self.root,options.bridge)
        else:
            self.player = Player(self.root, options.exe.resolve(), options.data.resolve(),
                                 options.slot.resolve(), options.visible, options.story)
        self.selected = {}
        self.runs = {}
        self.generation = 0
        self.diagnostic = None
        self.candidate = None
        self.timings = {}
        # Keep errors in existing author files reachable through the same IPC
        # and ledger. Profile/path failures before this point are not editable.
        self.repairing = False
        revision = self.project.revision()
        try:
            self.build(revision, {})
        except ProjectError as exc:
            if not (getattr(options,"repair_on_error",False) and
                    exc.diagnostic["code"] in {"project.failed","build.failed","tool.failed"}):
                raise
            self.repairing = True
        self.active = self.healthy = self.candidate
        self.checkpoint = {}
        self.last = {}

    def build(self, revision, edits, save=False):
        self.candidate = None
        start = now_us()
        try:
            result = self.project.check(revision, edits, save)
        except ProjectError as exc:
            self.diagnostic = exc.diagnostic
            atomic(self.root / "last-diagnostic.json", self.diagnostic)
            raise
        self.timings[result["root"]] = (start, now_us(), "warm" if result["reused"] else "cold")
        self.candidate = result
        return result

    def launch(self, candidate):
        self.project.verify(candidate)
        state = self.player.start(candidate)
        self.generation += 1
        self.active = candidate
        self.last = state
        return state

    def status(self):
        state = self.player.send("status")
        require(state["lockSha256"] == self.active["digest"] and state["lock"] == self.active["plan"]["lock"],
                "runtime.lock", "Loaded registry does not match the signed candidate")
        self.last = state
        return state

    def pid(self):
        return self.player.pid if self.headless else self.player.process.pid

    def assets(self):
        return [dict(id=f, path=f, guid=uuid.uuid5(uuid.NAMESPACE_URL, "pal4-vk:/" + f).hex)
                for f in self.project.files()]

    def inspect(self):
        if not self.repairing and self.player.alive:
            try:
                self.status()
            except ProjectError as exc:
                if self.player.alive:
                    raise
                self.diagnostic = exc.diagnostic
        live = not self.repairing and self.player.alive
        scene = self.last.get("scene",{}) if live else {}
        extra = {}
        if self.repairing:
            revision = self.project.revision()
            ready = self.candidate is not None and self.candidate["revision"] == revision
            action = "runtime.start" if ready else "project.check"
            if self.project.drafts:
                action = "project.read"
            if self.player.alive:
                action = "restart-session"
            extra["repair"] = dict(next=action, candidateCurrent=ready, packages=list(self.project.packages),
                                   candidateRevision=self.candidate["revision"] if self.candidate else "",
                                   cleanupRequired=self.player.alive)
        return dict(engine="PAL4 VK", platform="windows-x64", workspace=str(self.project.workspace),
                    mode="bridge" if self.headless else "game",
                    testSlot=None if self.headless else self.player.inputs["0.dat"],
                    scene="/".join([scene.get("world",""),scene.get("name","")]) if scene else "",
                    state=scene, pid=self.pid() if live else 0, processEpoch=self.player.epoch,
                    lock=self.last["lockSha256"] if live else "", activeRevision=self.active["revision"] if live else "",
                    selected=self.selected, dirty=bool(self.project.drafts), drafts=list(self.project.drafts),
                    files=self.project.files(), assets=self.assets(), paused=self.last.get("paused") if live else False,
                    frame=self.last.get("frame") if live else None, seconds=self.last.get("seconds") if live else None,
                    checkpointId=self.checkpoint.get("checkpointId",""), runs=list(self.runs),
                    candidate=self.candidate["digest"] if self.candidate else "", alive=live,
                    crosscheckEnabled=self.cross_lab is not None, diagnostic=self.diagnostic,
                    engineSdk=self.sdk.summary() if self.sdk else None, **extra)

    def start_repaired(self, revision, digest):
        require(self.repairing and not self.player.alive and self.generation == 0,
                "repair.inactive", "Only available before the first preview after a failed initial build")
        require(not self.project.drafts, "draft.conflict", "Save or discard editor drafts first")
        candidate = self.candidate
        require(candidate and candidate["revision"] == revision and candidate["digest"] == digest,
                "candidate.stale", "Check the current working tree before starting")
        try:
            self.initial_frame = self.launch(candidate).get("sceneFrame")
            self.status()  # Require both the exact signed lock and its digest, also on the bridge.
            if not self.headless:
                self.capture()
            # A successful check might have been followed by further edits
            # before this first start. Only the actually loaded ABI is baseline.
            self.project.verify(candidate)
            baseline = structure(Path(candidate["sources"]), self.project.packages)
            require(self.project.revision() == revision, "revision.stale", "Sources changed during startup")
        except Exception as exc:
            # No preview has been published. Keep the process epoch monotonic,
            # but don't claim a live generation or reuse a failed staging tree.
            self.generation = 0
            self.active = self.healthy = self.candidate = None
            self.checkpoint = {}
            self.last = {}
            error = exc if isinstance(exc,ProjectError) else ProjectError("repair.start",str(exc))
            self.diagnostic = dict(error.diagnostic,stage="startup",revision=revision)
            try:
                self.player.close()
                (self.root / "checkpoint.json").unlink(missing_ok=True)
            except Exception as cleanup:
                self.diagnostic["cleanupError"] = str(cleanup)
            atomic(self.root / "last-diagnostic.json", self.diagnostic)
            raise ProjectError(**self.diagnostic) from exc
        self.project.baseline = baseline
        self.healthy = candidate
        self.repairing = False
        self.diagnostic = None
        return dict(lock=digest, revision=revision, pid=self.pid(), checkpointId=self.checkpoint.get("checkpointId",""),
                    processEpoch=self.player.epoch, started=True, executed=False)

    def capture(self):
        state = self.status()
        require(state["paused"] and not state["pinned"] and state["scene"]["state"] == 1
                and not state["scene"]["waiting"] and state["sceneFrame"] == self.initial_frame,
                "checkpoint.unstable", "Use runtime.restore to return to the stable slot boundary")
        self.player.verify_inputs()
        # The checkpoint is the saved slot plus deterministic route prefix; not a serialized VM.
        identity = dict(inputs=self.player.inputs, gameSeed=1, combatSeed=1,
                        scene=state["scene"], inputFrame=state["sceneFrame"])
        key = sha(json.dumps(identity, sort_keys=True).encode())
        image = snapshot(self.player, state, self.root / ("start-" + uid() + ".png"))
        self.checkpoint = dict(**identity, checkpointId=key, screenshot=image,
                               generation=self.generation, frame=state["frame"], lock=self.active["digest"],
                               slot=str(self.player.checkpoint / "0.dat"), inputLog=str(self.player.checkpoint / "inputs.txt"),
                               randomSamples=[], randomSource="Seed 1; actual draws recorded per impact",
                               notReplayed=["wall clock", "audio", "external side effects", "GPU scheduling"])
        atomic(self.root / "checkpoint.json", self.checkpoint)
        return self.checkpoint

    def apply(self, candidate):
        require(candidate and not candidate["requiresRestart"], "runtime.restart_required",
                "Structure or persistent state changed; migration or restart required")
        self.project.verify(candidate)
        previous = self.status()
        state = self.player.send("apply", expectedGeneration=previous["generation"], root=candidate["root"])
        require(state["generation"] == previous["generation"] + 1 and state["lockSha256"] == candidate["digest"],
                "runtime.lock", "Unexpected activation receipt")
        self.active = candidate
        self.generation += 1
        self.last = state
        return dict(lock=state["lockSha256"], nativeGeneration=state["generation"], frame=state.get("frame"),
                    boundary="between actions", engineRestarted=False, sceneRebuilt=False, executed=False,
                    pid=self.pid())

    def replay(self, params):
        cp = self.checkpoint
        require(cp and params["checkpointId"] == cp["checkpointId"], "checkpoint.missing", "Unknown checkpoint")
        event = params["event"]
        require(event in ("combat.physical:1", "combat.physical:2"), "event.unsupported", event)
        count = int(event[-1])
        state = self.status()
        require(state["paused"], "runtime.running", "Pause the preview before replay")
        self.player.verify_inputs()
        run = uid()
        start_us = now_us()
        receipt = self.player.send("replay", runId=run, hits=count)
        info = collect(self.player, receipt, state, self.active, cp, run, count, self.generation, start_us)
        self.last = self.status()
        require(self.last["frame"] == receipt["frame"] and self.last["runId"] == run,
                "event.stale", "Game advanced after receipt")
        self.healthy = self.active
        begin, built, mode = self.timings[self.active["root"]]
        first_hit = info["hits"][0]["hitUs"]
        info["timingMs"] = dict(saveToBuild=(built-begin)/1000, buildToFirstHit=(first_hit-built)/1000,
                                checkpointToEvent=(info["eventUs"]-start_us)/1000,
                                eventToEvidence=(now_us()-info["eventUs"])/1000)
        info["cache"] = mode
        info["firstReplayOfBuild"] = not any(r["buildUs"] == built for r in self.runs.values())
        info["buildUs"] = built
        info["functions"] = self.active["plan"]["functions"]
        atomic(self.root / "runs" / run / "evidence.json", info)
        self.runs[run] = info
        return summary(info)

    def restore(self, revision):
        target = self.healthy
        self.project.restore(revision, target)
        restarted = not self.player.alive
        if self.headless:
            if restarted:
                self.launch(target)
            elif target != self.active:
                self.apply(target)
            self.candidate = target
            return dict(engineRestarted=restarted, sceneRebuilt=False, lock=self.status()["lockSha256"],
                        revision=target["revision"], pid=self.pid(), recovered="sources, packages")
        if restarted:
            self.launch(target)
        else:
            self.player.verify_inputs()
            if not self.status()["paused"]:
                self.player.send("pause")
            self.player.send("reset")
            if target != self.active:
                self.apply(target)
        self.candidate = target
        cp = self.capture()
        return dict(engineRestarted=restarted, sceneRebuilt=True, lock=target["digest"],
                    revision=target["revision"], checkpointId=cp["checkpointId"],
                    frame=cp["frame"], pid=self.player.process.pid, recovered="sources, packages, test slot",
                    notReverted=cp["notReplayed"])

    def registry(self, key):
        state = self.status()
        functions = self.active["plan"]["functions"]
        lock = state["lock"]
        if key in lock["providers"]:
            providers = lock["providers"][key]
            keys = [k for k in functions if k.split("/")[0] in providers]
        elif key in functions:
            providers = [key.split("/")[0]]
            keys = [key]
        else:
            raise ProjectError("registry.missing", "Unknown interface or function", key=key)
        return dict(key=key, providers=providers, signatures=[functions[k] for k in keys],
                    hooks=lock["hooks"], loaded=state["loaded"], lock=state["lockSha256"],
                    sources=self.active["sources"], settings=lock["settings"], functions=functions)

    def explain(self, args):
        if args.get("key"):
            key=args["key"]
            state=self.status()
            lock=state["lock"]
            sources=Path(self.active["sources"])
            hooks=lock.get("hooks",{}).get(key,{})
            rows=[]
            for package in lock["order"]:
                path=sources/package/"mod.json"
                if not path.is_file():continue
                m=json.loads(path.read_bytes())
                for field in ("resources","events","provides"):
                    if key not in m.get(field,{}):continue
                    declaration=m[field][key]
                    selected=(package==lock["resources"].get(key) if field=="resources" else
                              package in lock["providers"].get(key,[]) if field=="provides" else True)
                    rows.append(dict(package=package,manifest=package+"/mod.json",
                                     field=field+"."+key,declaration=declaration,selected=selected,
                                     source=declaration if field=="resources" else m.get("entry",m.get("wasmSource"))))
            require(rows or hooks,"trace.missing","Key not in this generation",key=key)
            return dict(key=key,mode="resolution",generation=state["generation"],lock=state["lockSha256"],
                        declarations=rows,hooks=hooks,executed=False)
        if args.get("runId"):
            run = self.get_run(args["runId"])
            hit = run["hits"][-1]
            catalog = run["functions"]
        else:
            self.status()
            hit = self.player.send("probe", input=physical_case())
            require(hit["lock"] == self.active["digest"] and hit["generation"] == self.last["generation"],
                    "trace.stale", "Probe from unexpected generation")
            catalog = self.active["plan"]["functions"]
        path = []
        for step in hit["trace"]:
            if step["target"] != TARGET:
                continue
            handler = step["handler"]
            fn = catalog[TARGET] if step["phase"] == "original" else next(
                (f for k,f in catalog.items() if k.split("/")[0] + "/" + f["name"] == handler), None)
            path.append({**step, "function":fn})
        cap = next((h for h in path if h["handler"] == "demo.cap/limit" and h["result"] < h["input"]), None)
        return dict(lock=hit["lock"], provider=hit["provider"], nativeGeneration=hit["generation"],
                    mode="replay" if args.get("runId") else "isolated probe", chain=path, damage=hit["damage"],
                    limitedBy=cap, reason="later cap reduced the boosted magnitude" if cap else "cap did not reduce result")

    def get_run(self, key):
        require(key in self.runs, "run.missing", "No committed evidence for " + key)
        return self.runs[key]

    def call(self, method, a):
        p = self.project
        require(method in METHODS, "method.unknown", str(method))
        revision = a.get("expectedRevision")
        if method in WRITES:
            require(isinstance(revision, str) and type(a.get("expectedGeneration")) is int,
                    "version.required", "Both expectedRevision and expectedGeneration are required")
            require(a["expectedGeneration"] == self.generation, "generation.stale", "Runtime changed")
            if method != "project.check":
                require(revision == p.revision(), "revision.stale", "Text project changed")
        if method == "session.inspect":
            return self.inspect()
        if method == "runtime.start":
            require(set(a) == {"expectedRevision","expectedGeneration","digest"},
                    "repair.request","Pass only the checked digest, revision and generation")
            return self.start_repaired(revision, a["digest"])
        repairing = getattr(self,"repairing",False)
        if repairing:
            require(method in {"session.select","project.read","project.draft","project.discard","project.check"}
                    or method.startswith("sdk."), "repair.required",
                    "No preview is active. Inspect the diagnostic, check a fix and use runtime.start.")
        if method == "runtime.bridgeImpact":
            require(self.headless, "bridge.required", "Not available on the game thread")
            self.status()
            return self.player.impact()
        if self.headless and method in {"checkpoint.capture","replay.until","runtime.pause","runtime.step",
                                        "runtime.resume","capture.diff","visual.inspect","visual.wait"}:
            raise ProjectError("bridge.unsupported","This operation requires a game process")
        if method in {"visual.inspect","visual.wait"}:
            from visual import observe
            self.status()
            return observe(self.player,self.root,method=="visual.wait",a)
        if method.startswith("sdk."):
            require(self.sdk is not None, "sdk.missing", "Start the session with --surface functions.json")
            if method=="sdk.search":
                return self.sdk.search(**a)
            if method=="sdk.audit":
                data=self.sdk.audit(a["id"])
                if not repairing and self.player.alive:
                    state=self.status(); prefix="@engine/native::"+a["id"]+"."
                    data["live"]={"generation":state["generation"],"lock":state["lockSha256"],
                                  "hits":{k:v for k,v in state.get("engineHits",{}).items() if k.startswith(prefix)},
                                  "failures":{k:v for k,v in state.get("engineFailures",{}).items() if k.startswith(prefix)}}
                return data
            if method=="sdk.inspect":
                data = self.sdk.inspect(a["id"])
                if data["kind"]=="function" and not repairing and self.player.alive:
                    state = self.status()
                    prefix = "@engine/native::" + a["id"] + "."
                    def matching(entries):
                        return {k:v for k,v in entries.items() if k.startswith(prefix)}
                    data["live"] = dict(generation=state["generation"], lock=state["lockSha256"],
                                        hooks=matching(state["lock"]["hooks"]),
                                        hits=matching(state.get("engineHits",{})),
                                        failures=matching(state.get("engineFailures",{})))
                return data
            if method=="sdk.types":
                return self.sdk.declarations(a["id"])
            if method=="sdk.hook":
                return propose(p,self.sdk,a)
        if method == "session.select":
            match = next((x for x in self.assets() if any(k in a for k in x)
                          and all(a[k] == x[k] for k in x if k in a)), None)
            require(match, "asset.invalid", "Asset identity mismatch")
            if a.get("dirty"):
                p.draft(match["path"], a["editorText"])
            self.selected = match
            return dict(selected=match, dirty=bool(p.drafts))
        if method == "project.read":
            path = a["path"]
            return dict(path=path, text=p.read(path,raw=a.get("raw",False)), draft=p.drafts.get(path))
        if method == "project.draft":
            p.draft(a["path"], a["text"])
            return dict(dirty=True)
        if method == "project.discard":
            p.discard(a["path"])
            return dict(dirty=bool(p.drafts))
        if method == "project.check":
            c = self.build(revision, a.get("edits",{}), a.get("saveDraft",False))
            if repairing:
                self.diagnostic = None
                return dict(digest=c["digest"], reused=c["reused"], sdk=c["sdk"], types="passed",
                            contracts=c["contracts"], applied=False, executed=False, impact=None,
                            changeDisposition="first-start-required", next="runtime.start")
            lock = c["plan"]["lock"]
            return dict(digest=c["digest"], reused=c["reused"], sdk=c["sdk"], types="passed",
                        dependencies=lock["edges"], hooks=lock["hooks"], functions=c["plan"]["functions"],
                        conflicts=[], migration="review" if c["requiresRestart"] else "none",
                        requiresRestart=c["requiresRestart"], contracts=c["contracts"],
                        impact=impact(self.active,c),
                        changeDisposition="restart-required" if c["requiresRestart"] else "hot-reload-candidate",
                        rebuiltPackages=[name for name in c["plan"]["lock"].get("order",[]) if name not in c["reused"]],
                        applied=False)
        if method == "runtime.crosscheck":
            require(self.cross_lab is not None,"lab.disabled","Reopen with an explicit private lab configuration")
            require(set(a)<={"expectedRevision","expectedGeneration","edits","saveDraft"},
                    "lab.request","Crosscheck accepts only revision, generation, edits and saveDraft")
            return iterate(self,revision,a.get("edits",{}),a.get("saveDraft",False),lab=self.cross_lab)
        if method == "runtime.iterate":
            return iterate(self,revision,a.get("edits",{}),a.get("saveDraft",False))
        if method=="capabilities.audit":
            live=self.status()
            table=self.player.send("capabilities.inspect")
            candidate=self.candidate or self.active
            reports={}
            for owner,row in candidate["contracts"].items():
                available=set(table)|set(live["lock"].get("capabilities",[]))
                reports[owner]={**row,
                    "missing":sorted(set(row.get("requires",[]))-available),
                    "degraded":sorted(set(row.get("optional",[]))-available)}
            return dict(contracts=reports,digest=candidate["digest"],generation=live["generation"])
        if method=="trace.inspect":
            live=self.status()
            args={k:a[k] for k in ("key","owner","after","generation") if k in a}
            info=self.player.send(method,**args)
            info["presentation"]=live.get("scene",{}).get("extensions",{})
            info["resolvedViewOwners"]={k:v for k,v in live["lock"]["resources"].items()
                if k.startswith(("view/","camera/layer/"))}
            return info
        if method in {"capabilities.inspect","scope.inspect"}:
            self.status()
            return self.player.send(method)
        if method in {"reload.plan","reload.apply"}:
            c = self.candidate
            require(c and a["digest"] == c["digest"] and c["revision"] == p.revision(),
                    "candidate.stale", "Recheck the signed workspace first")
            self.project.verify(c)
            before = self.status()
            plan = self.player.send("reload.plan",expectedGeneration=before["generation"],root=c["root"])
            plan["impact"]=impact(self.active,c)
            if plan["hot"]:
                require(plan["digest"] == c["digest"], "runtime.lock", "Preview digest mismatch")
            if c["requiresRestart"] and plan["hot"]:
                plan.update(hot=False,boundary="restart",structural=c["requiresRestart"])
            plan["changed"] = [k for k,v in c["plan"]["lock"]["packages"].items()
                               if before["lock"]["packages"].get(k) != v]
            plan["removed"] = sorted(set(before["lock"]["packages"]) - set(c["plan"]["lock"]["packages"]))
            if method == "reload.plan" or not plan["hot"]:
                return plan
            return self.apply(c)
        if method == "runtime.apply":
            c = self.candidate
            require(c and a["digest"] == c["digest"] and c["revision"] == revision, "candidate.stale",
                    "Check the current working tree before applying")
            return self.apply(c)
        if method == "runtime.restore":
            return self.restore(revision)
        if method in ("runtime.pause","runtime.step","runtime.resume"):
            frames = a.get("frames",0)
            require(type(frames) is int and 0 <= frames <= 600, "frames.invalid", "Expected 0..600 frames")
            return self.player.send(method.split(".")[1], frames=frames)
        if method == "registry.resolve":
            return self.registry(a.get("key","combat.physical"))
        if method == "trace.explain":
            return self.explain(a)
        if method == "checkpoint.capture":
            return self.capture()
        if method == "replay.until":
            return self.replay(a)
        if method == "capture.diff":
            before, after = [self.get_run(a[k]) for k in ("before","after")]
            state = self.status()
            require(after["generation"] == self.generation and after["processEpoch"] == self.player.epoch
                    and state["runId"] == after["runId"] and state["frame"] == after["frame"],
                    "diff.stale", "After must be the current execution, not an earlier receipt")
            return compare(before, after, self.root / "runs")
        raise ProjectError("method.unknown", method)

    def handle(self, request):
        rid = validate_id(request["requestId"])
        cache = self.root / "ledger" / (rid + ".json")
        digest = sha(json.dumps(request, sort_keys=True).encode())
        response = dict(sessionId=self.id, requestId=rid, ok=False, data={})
        try:
            require(request["sessionId"] == self.id, "session.stale", "Wrong session")
            if cache.exists():
                old = json.loads(cache.read_bytes())
                require(old["digest"] == digest, "request.conflict", "Request ID already used with different arguments")
                return old["reply"]
            response["data"] = self.call(request["method"], request["params"])
            response["ok"] = True
        except ProjectError as exc:
            response["error"] = exc.diagnostic
        except (TypeError, KeyError, ValueError, AttributeError, OSError) as exc:
            response["error"] = dict(code="request.invalid", message=str(exc))
        try:
            revision = self.project.revision()
        except (ProjectError, OSError, ValueError) as exc:
            # A changed profile or missing directory can break even the receipt
            # footer. Do not silently lose the IPC file or retry a completed write.
            revision = None
            reason = exc.diagnostic if isinstance(exc,ProjectError) else {"message":str(exc)}
            if response["ok"]:
                response.update(ok=False,error=dict(code="revision.unavailable",cause=reason,
                    message="Operation completed but workspace changed. Inspect before retrying.",
                    operationCompleted=True))
            else:
                response["revisionError"] = reason
        response.update(projectRevision=revision, runtimeGeneration=self.generation)
        if not cache.exists() and request.get("sessionId") == self.id:
            atomic(cache, dict(digest=digest,reply=response))
        return response

    def serve(self):
        try:
            if not self.repairing:
                self.initial_frame = self.launch(self.active).get("sceneFrame")
                if not self.headless:
                    self.capture()
            atomic(self.root / "session.json", dict(sessionId=self.id, workspace=str(self.project.workspace)))
            print("Author repair ready (no runtime):" if self.repairing else
                  "VK bridge ready:" if self.headless else "VK preview ready:", self.root, flush=True)
            while not (self.root / "stop").exists():
                for path in (self.root / "gui/in").glob("*.json"):
                    try:
                        request = json.loads(path.read_bytes())
                        if path.stem != request["requestId"]:
                            raise ValueError("Wrong request filename")
                        reply = self.handle(request)
                        path.unlink()
                        atomic(self.root / "gui/out" / path.name, reply)
                    except PermissionError:
                        # The file may be visible before MoveFileEx releases it.
                        continue
                    except Exception:
                        traceback.print_exc()
                        path.unlink(missing_ok=True)
                time.sleep(.01)
        finally:
            self.player.close()
            (self.root / "session.json").unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("session","exe","data","slot","host","clang","key","workspace","bridge"):
        parser.add_argument("--" + name, type=Path, required=name in {"session","host","clang","key"})
    parser.add_argument("--cross-lab",type=Path,help="Opt in to overwriting the designated disposable emulator test profile")
    parser.add_argument("--visible", action="store_true")
    parser.add_argument("--repair-on-error",action="store_true",help="Keep MCP available if the initial package check fails")
    parser.add_argument("--surface", type=Path, help="Engine functions.json matching this preview host")
    parser.add_argument("--story", action="store_true", help="Use M01 scripted encounter for suspended-call tests")
    args = parser.parse_args()
    if args.bridge and any((args.exe,args.data,args.slot,args.story,args.visible)):
        parser.error("--bridge does not start a game or use a save slot")
    if not args.bridge and not all((args.exe,args.data,args.slot)):
        parser.error("provide --exe, --data and --slot, or --bridge PATH")
    Session(args).serve()
