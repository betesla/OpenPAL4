"""Trusted local manager-to-healthy-engine handoff; no shell or package paths."""
import json
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from engines import EngineStore, grid_world, mod_root_hash, atomic as engine_atomic
from manager import ManagerError, read, atomic


def _generation(manager, active):
    if not active or not active.startswith("candidate-") or Path(active).name != active:
        raise ManagerError("launch.noConfig", "No active configuration")
    root = manager.root / "generations" / active
    if root.resolve() != manager.root.resolve() / "generations" / active:
        raise ManagerError("launch.changed", "Configuration must not be a link")
    manager._verify_generation(root, read(root / "installed.json", {}))
    args = ["plan", root / "library", root / "trust.json", root / "profile.json"]
    if (root / "previous.json").exists():
        args.append(root / "previous.json")
    plan = manager._call(*args)
    if any(k.startswith(("stream/", "vfs/")) for k in plan["lock"].get("resources", {})):
        manager._blocks.verify_plan(plan)
    if plan["lock"] != read(root / "lock.json", None):
        raise ManagerError("launch.changed", "Active configuration no longer resolves identically")
    return root, plan


def _binding(store, entry):
    return dict(engineRoot=str(store.root), **{key: entry[key] for key in
                ("slot", "branch", "lock", "planned", "modRootSha256")})


def _check_pair(manager, store, state, entry):
    if not state.get("binding") and not entry.get("planned"):
        return  # Legacy pair: still verified against full lock and branch bytes.
    if (entry.get("managerRoot") != str(manager.root) or state.get("active") != entry.get("planned")
            or state.get("binding") != _binding(store, entry)):
        raise ManagerError("launch.mismatch", "Interrupted or unrelated binding; recover before launch")


def _commit_pair(manager, store, before, state, entry):
    binding = _binding(store, entry)
    state.update(previous=state["active"], active=binding["planned"], binding=binding)
    try:
        atomic(manager.root / "state.json", state)
    except BaseException:
        engine_atomic(store.state, before)
        raise
    return binding


def bind_engine(manager, store, slot, *, candidate=None, saves=None):
    """Health-check a private branch before publishing any configuration change."""
    with manager._writer(), store._exclusive():
        state, before = manager._state(), store._state()
        if before.get("pending"):
            raise ManagerError("engine.pending", "Recover the interrupted health check first")
        active = next(iter(before["healthy"]), None)
        if active is not None:
            _check_pair(manager, store, state, active)
            oldbranch,_=store._branch(active)
            live_root=oldbranch/"mod-root";pending=live_root/"live-settings.json"
            if os.path.lexists(pending) or (candidate is not None and "proposalRevision" in candidate):
                from live_proposals import guarded
                if not os.path.lexists(pending) or candidate is None or not guarded(live_root,candidate.get("proposalRevision")):
                    raise ManagerError("live.pending", "Commit pending settings through the locked merge API")
        elif state.get("binding"):
            raise ManagerError("engine.missing", "Bound engine store missing")
        if candidate is None:
            root, plan = _generation(manager, state.get("active"))
        else:
            if "expectedActive" in candidate and candidate["expectedActive"] != state["active"]:
                raise ManagerError("live.stale", "Active configuration changed after preview")
            root, plan = manager._validate_candidate(state, candidate)
        # Legacy snapshots contained disabled packages. Never carry these into
        # a newly created branch; re-preview to stage just the selected bytes.
        if set(read(root / "trust.json", {})) != set(plan["lock"]["packages"]):
            raise ManagerError("engine.legacy", "Preview the legacy configuration before binding")
        base = plan["lock"]["base"]
        signer = read(root / "trust.json", {})[base]
        inherit_progress = False
        if saves is None and active is not None:
            for previous in before["healthy"]:
                if previous.get("managerRoot") != str(manager.root) and not (
                        previous is active and previous.get("modRootSha256") == mod_root_hash(root)):
                    continue
                source, old_lock = store._branch(previous)
                if (old_lock.get("base") == base and grid_world(old_lock) == grid_world(plan["lock"])
                        and read(source / "mod-root/trust.json", {}).get(base) == signer):
                    saves = source / "user/save"
                    inherit_progress = True
                    break
        expected = mod_root_hash(root)
        entry = store._activate(slot, root / "lock.json", saves=saves, mod_root=root,
                                binding={"planned": root.name, "managerRoot": str(manager.root)},
                                inherit_progress=inherit_progress)
        try:
            _, lock = store._branch(entry)
            if (lock != plan["lock"] or expected != entry.get("modRootSha256")
                    or mod_root_hash(root) != expected):
                raise ManagerError("engine.changed", "Branch changed during health check")
        except BaseException:
            engine_atomic(store.state, before)
            raise
        return _commit_pair(manager, store, before, state, entry)


def _restore_pair(manager, store, rollback, require_base=False):
    # The manager marker is committed last. A crash after engine publication
    # leaves a mismatched pair, which cannot launch; prefer the committed branch.
    import zipfile
    with manager._writer(), store._exclusive():
        state, before = manager._state(), store._state()
        healthy = before["healthy"]
        committed = state.get("binding")
        if committed and committed["engineRoot"] != str(store.root):
            raise ManagerError("engine.store", "Wrong engine store for recovery")
        if rollback:
            if before.get("pending") or not healthy:
                raise ManagerError("engine.pending", "Recover first")
            _check_pair(manager, store, state, healthy[0])
            oldbranch,_=store._branch(healthy[0])
            if os.path.lexists(oldbranch/"mod-root"/"live-settings.json"):
                raise ManagerError("live.pending", "Merge or inspect the game's live settings first")
            start = 1
        else:
            start = next((i for i, e in enumerate(healthy)
                          if committed and e["branch"] == committed["branch"]), 0)
        for i in range(start, len(healthy)):
            entry = healthy[i]
            if entry.get("managerRoot") != str(manager.root):
                continue
            try:
                root, plan = _generation(manager, entry["planned"])
                _, lock = store._branch(entry)
                if lock != plan["lock"] or entry["modRootSha256"] != mod_root_hash(root):
                    continue
                with store._launch(entry):
                    pass  # Reverify native signature, ABI, archive and branch without running it.
            except (OSError, ValueError, ManagerError, EOFError, zipfile.BadZipFile):
                continue
            base_changed = False
            if rollback:
                current = manager.root / "generations" / state["active"]
                current_profile = read(current / "profile.json", {})
                target_profile = read(root / "profile.json", {})
                base = current_profile.get("base")
                if base and base == target_profile.get("base"):
                    current_rows = read(current / "installed.json", {})
                    target_rows = read(root / "installed.json", {})
                    if base not in current_rows or base not in target_rows:
                        raise ManagerError("base.rollback", "Bound generation lacks base revision")
                    if current_rows[base]["sha256"] != target_rows[base]["sha256"]:
                        if state["installed"].get(base) != current_rows[base]:
                            raise ManagerError("base.rollback", "Installed base changed since engine binding")
                        # The manager marker commits index, binding and active generation
                        # together, after publishing the independently verified engine.
                        state["installed"][base] = target_rows[base]
                        base_changed = True
                if require_base and not base_changed:
                    raise ManagerError("base.rollback", "Previous healthy branch has no earlier base revision")
            # Keep the committed former head reachable until the manager marker
            # is durable; a process crash between the two writes can recover it.
            changed = dict(before, healthy=healthy[i:] + healthy[:i], pending=None)
            if before.get("pending"):
                changed["failure"] = {"candidate": before["pending"], "reason": "interrupted"}
            engine_atomic(store.state, changed)
            return _commit_pair(manager, store, before, state, entry)
        if not healthy and before.get("pending") and not committed:
            engine_atomic(store.state, dict(before, pending=None,
                          failure={"candidate": before["pending"], "reason": "interrupted"}))
        raise ManagerError("engine.noHealthyBinding", "No usable bound configuration and engine")


def rollback_engine(manager, store):
    return _restore_pair(manager, store, True)


def rollback_engine_base(manager, store):
    return _restore_pair(manager, store, True, require_base=True)


def recover_engine(manager, store):
    return _restore_pair(manager, store, False)


def ui_arguments(ui):
    # An explicit trusted local path only. Without it the player retains its
    # normal discovery policy next to the selected game data.
    if ui is None:
        return []
    root = Path(ui)
    sentinel = root / "layouts" / "MainWindow.rml"
    if (not root.is_absolute() or not sentinel.is_file() or sentinel.resolve() != sentinel):
        raise ManagerError("launch.ui", "显式界面目录必须是本机已部署的 RmlUI 根目录。")
    return ["--rmlui-data", str(root)]


def verified_game(manager, store, run=subprocess.run, manager_exe=None, data=None, *, require_data=False, ui=None):
    """Hold the engine writer lock until the actual child exits.

    Revalidate the active native plan and exact private signed MOD snapshot;
    stale or mismatched plans never launch. Native engine code is not sandboxed.
    """
    with store._exclusive():
        active = manager._state().get("active")
        root, plan = _generation(manager, active)
        state = store._state()
        if state.get("pending") or not state.get("healthy"):
            raise ManagerError("launch.noEngine", "No healthy engine; recover or activate one")
        entry = state["healthy"][0]
        _check_pair(manager, store, manager._state(), entry)
        branch, lock = store._branch(entry)
        if lock != plan["lock"] or not entry.get("modRootSha256"):
            raise ManagerError("launch.mismatch", "Healthy engine does not use this signed configuration")
        if mod_root_hash(root) != entry["modRootSha256"]:
            raise ManagerError("launch.mismatch", "Signed package snapshot differs from healthy engine")
        with store._launch(entry) as (command, options):
            # Verify again while holding the engine lock, immediately before start.
            if manager._state().get("active") != active:
                raise ManagerError("launch.changed", "Active configuration changed before launch")
            if manager_exe is not None:
                exe = Path(manager_exe)
                if not exe.is_absolute() or exe.suffix.lower() != ".exe" or exe.is_symlink() or not exe.is_file():
                    raise ManagerError("launch.manager", "Invalid explicitly configured manager executable")
                options["env"]["PAL4_MANAGER_EXE"] = str(exe.resolve(strict=True))
            args = [*command, "--play"]
            if require_data and data is None and not grid_world(lock):
                raise ManagerError("launch.data", "此配置需要原版游戏数据，请先在启动器中选择数据目录。")
            if data is not None and not grid_world(lock):
                folder = Path(data)
                if not folder.is_absolute() or not (folder/"script.cpk").is_file():
                    raise ManagerError("launch.data", "Select a local original gamedata directory")
                args += ["--data", str(folder.resolve(strict=True))]
            if not grid_world(lock):
                args.extend(ui_arguments(ui))
            result = run(args, check=True, **options)
        return {"returncode": result.returncode, "planned": active,
                "engineSlot": entry["slot"], "privateBranch": str(branch),
                "runtimeLoaded": None}


def local_entry_config(path):
    """Read fixed local configuration installed next to an explicit exe."""
    path = Path(path)
    if path.is_symlink() or not path.is_file() or path.stat().st_size > 16384:
        raise ValueError("manager configuration missing or invalid")
    value = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(value, dict) or set(value) - {"host", "managerRoot", "engineRoot", "devSession", "data", "ui"}:
        raise ValueError("invalid manager configuration fields")
    for key in ("host", "managerRoot", "engineRoot"):
        if not isinstance(value.get(key), str) or not Path(value[key]).is_absolute():
            raise ValueError("manager configuration requires absolute paths")
    for key in ("data", "devSession", "ui"):
        if key in value and (not isinstance(value[key], str) or not Path(value[key]).is_absolute()):
            raise ValueError("invalid local path")
    return value
