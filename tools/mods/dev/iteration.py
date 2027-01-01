"""Compose the existing S3 writer and live VK channel; never simulate an activation."""
import json
import re

from project import ProjectError, run


def propose(project, sdk, options):
    """Return full-file edits suitable for project.check or runtime.iterate. No writes."""
    args = dict(options)
    package = args.pop("package", None)
    generated = sdk.hook(args.pop("id"), **args)
    hook = generated["hook"]
    actual = run([project.host, "engine-describe", hook["target"]])
    if actual.get("key") != hook["target"] or actual.get("fingerprint") != hook["fingerprint"]:
        raise ProjectError("sdk.mismatch", "Engine disagrees with this SDK. Regenerate the surface.")
    generated["hostVerified"] = True
    if not package:
        return generated
    if package not in project.packages:
        raise ProjectError("sdk.package", "Expected an editable session package")
    manifest_path = package + "/mod.json"
    manifest = json.loads(project.read(manifest_path))
    slot = "entry" if generated["language"] == "ts" else "wasmSource"
    if slot not in manifest:
        raise ProjectError("sdk.entry", "Package does not have the requested entry", field=slot)
    source_path = package + "/" + manifest[slot]
    source = project.read(source_path, raw=True)
    if any(path in project.drafts for path in (source_path,manifest_path)):
        raise ProjectError("draft.conflict", "Review and save the draft before generating hook edits")
    if re.search(r"\b" + re.escape(hook["handler"]) + r"\s*\(",source):
        raise ProjectError("sdk.handler", "Handler name already used", handler=hook["handler"])
    manifest.setdefault("hooks", []).append(hook)
    generated["edits"] = {manifest_path:json.dumps(manifest,ensure_ascii=False,indent=2)+"\n",
                          source_path:source.rstrip()+"\n\n"+generated["source"]}
    return generated


def restore_runtime(session, previous, attempted):
    """A rejected apply may be followed by a late success. Read the real registry first."""
    if not session.player.alive:
        session.initial_frame = session.launch(previous).get("sceneFrame")
        if not session.headless:
            session.capture()
        return "restarted"
    state = session.player.send("status")
    if state["lockSha256"] == previous["digest"] and state["lock"] == previous["plan"]["lock"]:
        session.last = state
        session.active = previous
        return "unchanged"
    if not attempted or state["lockSha256"] != attempted["digest"] or state["lock"] != attempted["plan"]["lock"]:
        raise ProjectError("runtime.unknown", "Live lock is neither the old nor the attempted generation")
    if session.active is not attempted:
        session.generation += 1
        session.active = attempted
    session.apply(previous)
    session.status()
    return "restored"


def iterate(session, revision, edits, save_draft, *, lab=None):
    p = session.project
    if not isinstance(edits,dict) or type(save_draft) is not bool:
        raise ProjectError("edit.invalid","Expected edits map and boolean saveDraft")
    p._guard(revision, edits, save_draft)
    before = session.status()
    if before["pinned"] or (not session.headless and not before["paused"]) or before.get("scene",{}).get("waiting"):
        raise ProjectError("runtime.busy","Pause between actions; suspended scripts cannot be replaced")
    previous = session.active
    p.verify(previous)
    originals = {name:p._path(name).read_bytes() for name in edits}
    # Any editor drafts are protected by Project._guard. Restore them on failure.
    drafts = {name:p.drafts[name] for name in edits if name in p.drafts}
    candidate = None
    attempted = False
    try:
        candidate = session.build(revision, edits, save_draft)
        if candidate["requiresRestart"]:
            raise ProjectError("runtime.restart_required","Structural changes require a restart",
                               paths=candidate["requiresRestart"])
        if p.revision() != candidate["revision"]:
            raise ProjectError("revision.stale","Workspace changed after preflight")
        if lab is not None:
            p.verify(candidate)
            plan=session.player.send("reload.plan",expectedGeneration=before["generation"],root=candidate["root"])
            if (not plan.get("hot") or plan.get("applied") is not False or
                    plan.get("digest")!=candidate["digest"] or plan.get("generation")!=before["generation"]):
                raise ProjectError("lab.preflight","Not a verified hot boundary",plan=plan)
        attempted = True
        receipt = session.apply(candidate)
        live = session.status()
        if live["generation"] != receipt["nativeGeneration"] or live["lockSha256"] != receipt["lock"]:
            raise ProjectError("runtime.lock","Post-apply generation does not match receipt")
        begin, built, mode = session.timings[candidate["root"]]
        result = dict(**receipt, activeRevision=candidate["revision"], previousLock=previous["digest"], sdk=candidate["sdk"],
                    verified=True, reused=candidate["reused"], cache=mode, buildMs=(built-begin)/1000,
                    hooks=live["lock"]["hooks"], engineFailures=live.get("engineFailures",{}))
        if lab is not None:
            result["crosscheck"]=lab.verify(session,previous,candidate,receipt)
            session.healthy=candidate
        return result
    except (ProjectError, OSError, ValueError, KeyError) as failure:
        cause = failure.diagnostic if isinstance(failure,ProjectError) else {"message":str(failure)}
        rollback = {"runtime":"unchanged","sources":"unchanged"}
        if attempted:
            try:
                rollback["runtime"] = restore_runtime(session,previous,candidate)
            except Exception as recovery:
                rollback["runtime"] = "unconfirmed"
                rollback["diagnostic"] = str(recovery)
        session.candidate = previous if session.active is previous else None
        try:
            # Do not use restore() here: it would also revert unrelated files a
            # developer edited before submitting this iteration.
            retained = []
            for name,data in originals.items():
                path = p._path(name)
                current = path.read_bytes()
                if current != data:
                    if current != edits[name].encode("utf-8"):
                        retained.append(name)
                        continue
                    path.write_bytes(data)
                if name in drafts:
                    p.draft(name,drafts[name])
            rollback["sources"] = "restored" if p.revision()==revision else "externally modified"
            if retained:
                rollback["retained"] = retained
        except (ProjectError,OSError) as recovery:
            rollback.update(sources="unconfirmed",sourceDiagnostic=str(recovery))
        raise ProjectError(cause.get("code","iteration.failed"),"Iteration rejected",cause=cause,
                           rollback=rollback) from failure
