"""Independent native Windows engine slots. Does not import the selected engine."""
import json
import os
import re
import secrets
import shutil
import subprocess
import tempfile
import zipfile
from contextlib import contextmanager
from pathlib import Path

from .package import bounded, digest, obj, require, source, unpack, verify


def atomic(path, value):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
        tmp.write(json.dumps(value, sort_keys=True).encode())
        tmp.flush()
        os.fsync(tmp.fileno())
    try:
        os.replace(tmp.name, path)
    finally:
        Path(tmp.name).unlink(missing_ok=True)


def read(path, default):
    return obj(bounded(path, 4 << 20)) if path.exists() else default


def compatible(m, lock):
    caps = set(m.get("nativeCapabilities", "").split(",")) - {""}
    require(lock.get("format") == 1 and lock.get("hostApi") == m["nativeAbi"]
            and isinstance(lock.get("packages"), dict) and lock.get("base") in lock["packages"], "lock.abi")
    needed = lock.get("capabilities", [])
    require(isinstance(needed, list) and all(isinstance(c, str) and c in caps for c in needed), "lock.capability")


def mod_root_hash(root):
    """Hash exact flat signed library and two configuration files."""
    root = Path(root)
    require(root.is_dir() and not root.is_symlink(), "modroot.invalid")
    require({"library", "profile.json", "trust.json"}.issubset({p.name for p in root.iterdir()}), "modroot.members")
    library = root / "library"
    require(library.is_dir() and not library.is_symlink(), "modroot.library")
    entries = [root / "profile.json", root / "trust.json", *sorted(library.iterdir())]
    require(2 < len(entries) <= 514, "modroot.count")
    h = __import__("hashlib").sha256()
    for path in entries:
        require(path.is_file() and not path.is_symlink() and not (hasattr(path, "is_junction") and path.is_junction()), "modroot.file")
        require(path.parent != library or (re.fullmatch(r"[a-z0-9][a-z0-9._-]{0,95}\.p4mod", path.name) is not None), "modroot.name")
        data = bounded(path, 64 << 20 if path.parent == library else 4 << 20)
        name = path.relative_to(root).as_posix().encode()
        h.update(len(name).to_bytes(4,"big") + name + len(data).to_bytes(8,"big") + data)
    return h.hexdigest()


def _publish_runtime_lock(branch, expected):
    """Bind the live writer to this private EngineStore generation, never to the export."""
    source = branch / "profile.lock"
    root = branch / "mod-root"
    target = root / "lock.json"
    require(root.is_dir() and root.resolve() == root and source.is_file() and
            source.resolve() == source and not source.is_symlink(), "branch.lockPath")
    raw = bounded(source, 4 << 20)
    require(digest(raw) == expected, "branch.lock")
    # Old branches have only profile.lock. Publish once without replacing
    # an existing generation lock (even when another writer wins the race).
    if not os.path.lexists(target):
        tmp = None
        try:
            with tempfile.NamedTemporaryFile(dir=root, prefix=".generation-", delete=False) as stream:
                tmp = Path(stream.name)
                stream.write(raw)
                stream.flush()
                os.fsync(stream.fileno())
            try:
                if os.name == "nt":
                    tmp.rename(target)  # Windows rename does not replace an existing target.
                else:
                    os.link(tmp, target)
            except FileExistsError:
                pass
        finally:
            if tmp is not None:
                tmp.unlink(missing_ok=True)
    require(target.is_file() and not target.is_symlink() and target.resolve() == target and
            bounded(target, 4 << 20) == raw, "branch.liveLock")


def grid_world(lock):
    """Only the selected base may supply the independent grid entry."""
    return lock.get("providers", {}).get("world.grid") == [lock.get("base")]


def copy_saves(source, target, grid=False):
    """Copy only slots and retained compatibility snapshots, never links or staging files."""
    source = Path(source).absolute()
    require(source.is_dir() and not source.is_symlink() and source.resolve() == source.parent.resolve() / source.name,
            "branch.source")
    for item in source.iterdir():
        if grid:
            if item.name == "world.dat":
                require(item.is_file() and not item.is_symlink(), "branch.world")
                shutil.copyfile(item, target / item.name)
            continue
        if re.fullmatch(r"[0-9]+\.(dat|png)", item.name, re.I):
            require(item.is_file() and not item.is_symlink(), "branch.source")
            shutil.copyfile(item, target / item.name)
        elif item.name == ".pal4-branches":
            require(item.is_dir() and not item.is_symlink() and item.resolve() == source.resolve() / item.name,
                    "branch.source")
            saved = target / item.name
            saved.mkdir()
            for retained in item.iterdir():
                if re.fullmatch(r"[0-9]+-[0-9]+-[0-9]+\.dat", retained.name):
                    require(retained.is_file() and not retained.is_symlink(), "branch.source")
                    shutil.copyfile(retained, saved / retained.name)


def copy_progress(source, target):
    """Carry all managed campaigns into a new binding, never arbitrary import siblings."""
    parent = Path(source).resolve() / ".pal4-profiles"
    if not parent.exists() and not parent.is_symlink():
        return
    require(parent.is_dir() and parent.resolve() == parent, "branch.profiles")
    for folder in parent.iterdir():
        if not re.fullmatch("[0-9a-f]{64}", folder.name):
            continue  # stale staging directories never become campaigns
        require(folder.is_dir() and folder.resolve() == folder, "branch.profile")
        out = Path(target) / ".pal4-profiles" / folder.name
        (out / "save").mkdir(parents=True)
        copy_saves(folder / "save", out / "save")
        for name in ("config.cfg", "pal4.set", "pal4-port.set"):
            file = folder / name
            if file.exists():
                require(file.is_file() and not file.is_symlink() and file.stat().st_size <= 96 << 20, "branch.config")
                shutil.copyfile(file, out / name)


def progress_summary(engine_root, binding):
    """Read-only inventory for the currently bound executable, not the next candidate."""
    if not binding:
        return {}
    try:
        root = Path(engine_root).resolve()
        require(str(root) == binding["engineRoot"] and re.fullmatch("[0-9a-f]{32}", binding["branch"]), "binding")
        branch = root / "branches" / binding["branch"]
        require(branch.resolve() == branch, "branch")
        raw = bounded(branch / "profile.lock", 4 << 20)
        require(digest(raw) == binding["lock"], "lock")
        lock = obj(raw)
        if grid_world(lock) or not ("saveRouter" in lock or "saveBranch" in lock):
            return {}
        folder = branch / "user"
        if "saveBranch" in lock:
            require(re.fullmatch("[0-9a-f]{64}", lock["saveBranch"]), "branch.profile")
            folder = folder / ".pal4-profiles" / lock["saveBranch"]
        folder = folder / "save"
        require(folder.resolve() == folder, "branch.save")
        slots = sorted(int(f.stem) for f in folder.iterdir()
                       if re.fullmatch(r"(0|[1-9][0-9]?)\.dat", f.name) and not f.is_symlink()
                       and f.is_file()) if folder.is_dir() else []
        return {"当前存档目录": str(folder), "已有槽号": slots}
    except (OSError, ValueError, TypeError, KeyError, RuntimeError):
        return {"当前存档目录": "绑定不可用，请重新检查"}


def standalone(state):
    require(not any(entry.get("managerRoot") for entry in state["healthy"])
            and not (state.get("pending") or {}).get("managerRoot"), "engine.useManagerBinding")


class EngineStore:
    def __init__(self, root):
        self.root = Path(root).resolve()
        self.keys = self.root / "native-trust.json"
        self.state = self.root / "engines.json"
        self.slots = self.root / "slots"
        self.branches = self.root / "branches"

    @contextmanager
    def _exclusive(self):
        require(os.name == "nt", "native.windowsOnly")
        import msvcrt
        self.root.mkdir(parents=True, exist_ok=True)
        with (self.root / ".manager.lock").open("a+b") as f:
            f.seek(0)
            msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
            try:
                yield
            finally:
                f.seek(0)
                msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)

    def trust(self, publisher, key, *, accept_native=False):
        require(accept_native is True, "native.consent")
        require(re.fullmatch("[0-9a-f]{64}", key), "native.key")
        with self._exclusive():
            keys = read(self.keys, {})
            require(keys.get(source(publisher), key) == key, "native.keyChanged")
            keys[publisher] = key
            atomic(self.keys, keys)
            return {"source": publisher, "key": key}

    def _metadata(self, slot):
        require(re.fullmatch("[0-9a-f]{64}", slot), "slot.id")
        folder = self.slots / slot
        raw = bounded(folder / "manifest.json", 4096)
        require(digest(raw) == slot, "slot.identity")
        return verify(raw, bounded(folder / "signature", 64), read(self.keys, {}))

    def install(self, manifest, signature):
        manifest = Path(manifest)
        raw, sig = bounded(manifest, 4096), bounded(signature, 64)
        slot = digest(raw)
        with self._exclusive():
            m = verify(raw, sig, read(self.keys, {}))
            archive = manifest.parent / m["file"]
            require(archive.stat().st_size == m["size"], "zip.size")
            self.slots.mkdir(exist_ok=True)
            dest = self.slots / slot
            require(not dest.exists(), "slot.installed")
            with tempfile.TemporaryDirectory(dir=self.slots) as tmp:
                candidate = Path(tmp) / "candidate"
                candidate.mkdir()
                (candidate / "manifest.json").write_bytes(raw)
                (candidate / "signature").write_bytes(sig)
                shutil.copyfile(archive, candidate / "payload.zip")
                unpack(candidate / "payload.zip", m, Path(tmp) / "verify")
                candidate.rename(dest)
        return slot

    def _state(self):
        return read(self.state, {"healthy": [], "pending": None, "failure": None})

    def status(self):
        state = self._state()
        slots = {}
        if self.slots.exists():
            for item in sorted(self.slots.iterdir()):
                if re.fullmatch("[0-9a-f]{64}", item.name):
                    try:
                        slots[item.name] = self._metadata(item.name)
                    except (OSError, ValueError):
                        slots[item.name] = {"error": "slot.invalid"}
        return {**state, "active": next(iter(state["healthy"]), None), "installed": slots,
                "risk": "Native code runs with user privileges; private saves are copies, not a sandbox."}

    def _branch(self, entry):
        require(re.fullmatch("[0-9a-f]{32}", entry["branch"]), "branch.id")
        branch = self.branches / entry["branch"]
        for folder in (branch / "user/save", branch / "logs"):
            require(folder.is_dir() and folder.resolve() == folder, "branch.missing")
        raw = bounded(branch / "profile.lock", 4 << 20)
        require(digest(raw) == entry["lock"], "branch.lock")
        if "modRootSha256" in entry:
            require(mod_root_hash(branch / "mod-root") == entry["modRootSha256"], "branch.modroot")
        return branch, obj(raw)

    @contextmanager
    def _launch(self, entry):
        m = self._metadata(entry["slot"])
        branch, lock = self._branch(entry)
        compatible(m, lock)
        with tempfile.TemporaryDirectory(dir=self.root) as tmp:
            exe = unpack(self.slots / entry["slot"] / "payload.zip", m, Path(tmp))
            args = [exe]
            if "nativeBootstrap" in m:
                args.append(Path(tmp) / m["nativeBootstrap"])
            if grid_world(lock):
                require("modRootSha256" in entry, "world.snapshot")
                args.extend(["--world", branch / "mod-root"])
            args.extend(["--save-root", branch / "user", "--logs", branch / "logs"])
            env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("PAL4_", "PYTHON"))}
            env.update(PAL4_ENGINE_LOCK=str(branch / "profile.lock"), PAL4_ENGINE_SLOT=entry["slot"],
                       PAL4_ENGINE_LOCK_SHA256=entry["lock"], TEMP=tmp, TMP=tmp)
            if "streamStore" in entry:
                # Selected by the manager, never by an archive. Signed descriptors
                # pin every digest; no multi-GB copy into a private engine branch.
                path = Path(entry["streamStore"])
                # Empty descriptors need no directory. The host checks the selected
                # blocks before opening the chapter, including on a health run.
                require(path.is_absolute() and path.name == "store" and
                        path.resolve() == path, "branch.streamStore")
                env["PAL4_MOD_STORE"] = str(path)
            if "modRootSha256" in entry:
                # The same gate covers health, old healthy branches and rollback.
                # Keep profile.lock authoritative and all pending proposals intact.
                _publish_runtime_lock(branch, entry["lock"])
            yield args, {"cwd": branch, "env": env, "stdin": subprocess.DEVNULL,
                         "stdout": subprocess.DEVNULL, "stderr": subprocess.DEVNULL}

    def activate(self, slot, lock, saves=None, timeout=30, mod_root=None):
        with self._exclusive():
            standalone(self._state())
            return self._activate(slot, lock, saves, timeout, mod_root)

    def _activate(self, slot, lock, saves=None, timeout=30, mod_root=None, binding=None, *, inherit_progress=False):
        """Caller holds _exclusive, including when paired with a manager writer."""
        state = self._state()
        require(not state["pending"], "recovery.required")
        raw = bounded(lock, 4 << 20)
        compatible(self._metadata(slot), obj(raw))
        entry = {"slot": slot, "lock": digest(raw), "branch": secrets.token_hex(16)}
        if binding is not None:
            entry.update(binding)
        branch = self.branches / entry["branch"]
        branch.mkdir(parents=True)
        (branch / "profile.lock").write_bytes(raw)
        (branch / "logs").mkdir()
        target = branch / "user/save"
        target.mkdir(parents=True)
        if mod_root is not None:
            require(not Path(mod_root).is_symlink() and not (hasattr(Path(mod_root), "is_junction") and Path(mod_root).is_junction()), "modroot.invalid")
            source_root = Path(mod_root).resolve(strict=True)
            expected = mod_root_hash(source_root)
            target_root = branch / "mod-root"; target_root.mkdir()
            shutil.copytree(source_root / "library", target_root / "library")
            for name in ("profile.json", "trust.json"):
                shutil.copyfile(source_root / name, target_root / name)
            require(mod_root_hash(branch / "mod-root") == expected, "branch.modrootChanged")
            entry["modRootSha256"] = expected
            if any(k.startswith(("stream/", "vfs/")) for k in obj(raw).get("resources", {})):
                entry["streamStore"] = str(source_root.parent / "store")
        if saves is not None:
            copy_saves(saves, target, grid_world(obj(raw)))
            if inherit_progress and not grid_world(obj(raw)):
                copy_progress(Path(saves).parent, target.parent)
        state["pending"] = entry
        atomic(self.state, state)
        try:
            with self._launch(entry) as (args, opts):
                challenge = secrets.token_hex(32) + ":" + slot + ":" + entry["lock"]
                receipt = branch / "health"
                opts["env"].update(PAL4_ENGINE_CHALLENGE=challenge, PAL4_ENGINE_RECEIPT=str(receipt))
                probe = subprocess.run([*args, "--pal4-engine-health"], timeout=timeout,
                                       creationflags=subprocess.CREATE_NO_WINDOW, **opts)
                require(probe.returncode == 0, "health.exit")
                require(receipt.is_file() and bounded(receipt, 256) == challenge.encode(), "health.receipt")
                self._branch(entry)
        except Exception as exc:
            reason = str(exc) if type(exc) is ValueError else type(exc).__name__
            state.update(pending=None, failure={"candidate": entry, "reason": reason})
            atomic(self.state, state)
            raise
        state.update(healthy=[entry, *state["healthy"]], pending=None, failure=None)
        atomic(self.state, state)
        return entry

    def _restore(self, skip):
        with self._exclusive():
            state = self._state()
            standalone(state)
            if state["pending"]:
                state.update(failure={"candidate": state["pending"], "reason": "interrupted"}, pending=None)
                atomic(self.state, state)
            for i, entry in enumerate(state["healthy"][skip:], skip):
                try:
                    with self._launch(entry):
                        pass  # Verify only: no process started, no save migration.
                except (OSError, ValueError, RuntimeError, EOFError, zipfile.BadZipFile):
                    continue
                state["healthy"] = state["healthy"][i:]
                atomic(self.state, state)
                return entry
            raise ValueError("recovery.noHealthySlot")

    def rollback(self):
        return self._restore(1)

    def recover(self):
        return self._restore(0)

    def play(self):
        with self._exclusive():
            state = self._state()
            standalone(state)
            require(not state["pending"] and state["healthy"], "recovery.required")
            with self._launch(state["healthy"][0]) as (args, opts):
                return subprocess.run([*args, "--play"], check=True, **opts).returncode
