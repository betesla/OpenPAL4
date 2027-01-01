"""S7 local manager backend. No GUI, no game process, no external publishing."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import tempfile
import time
import urllib.error
import urllib.request
import uuid
from contextlib import contextmanager
from functools import wraps


class ManagerError(Exception):
    def __init__(self, code, message, **details):
        self.diagnostic = {"code": code, "message": message, **details}
        super().__init__(message)


def release_version(value):
    if not isinstance(value, str) or not re.fullmatch(r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)", value):
        raise ManagerError("base.version", "Cannot safely compare base release version")
    return tuple(map(int, value.split(".")))


def encoded(value):
    return json.dumps(value, sort_keys=True, ensure_ascii=False, separators=(",", ":")).encode("utf-8")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def file_digest(path):
    value = hashlib.sha256()
    with path.open("rb") as file:
        for block in iter(lambda: file.read(1024 * 1024), b""):
            value.update(block)
    return value.hexdigest()


def atomic(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp-" + uuid.uuid4().hex)
    try:
        with tmp.open("xb") as f:
            f.write(encoded(value)); f.flush(); os.fsync(f.fileno())
        os.replace(tmp, path)
    finally:
        tmp.unlink(missing_ok=True)


def read(path, default):
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else default


def identity(value):
    if not isinstance(value, str) or not re.fullmatch(r"[a-z0-9][a-z0-9._-]{0,95}", value):
        raise ManagerError("identity.invalid", "Invalid package or author ID")
    return value


def owns(record, package):
    return package in record.get("packages", ()) or any(
        package.startswith(prefix) for prefix in record["prefixes"])


def select_installed(installed, profile):
    ids = profile.get("enabled", [])
    if not isinstance(ids, list):
        raise ManagerError("profile.invalid", "Expected an enabled package list")
    selected = {identity(package) for package in ids}
    if "base" in profile:
        selected.add(identity(profile["base"]))
    # Native plan provides the missing-package diagnostics.
    return {package: record for package, record in installed.items() if package in selected}


def single_writer(method):
    @wraps(method)
    def wrapped(self, *args, **kwargs):
        with self._writer():
            return method(self, *args, **kwargs)
    return wrapped


class _Blocks:
    """One private physical store shared by all candidate generations."""
    def __init__(self, path):
        self.path = path
        self.verified = {}

    @staticmethod
    def lengths(data):
        if not isinstance(data, dict):
            raise ManagerError("stream.plan", "Expected a native stream plan")
        for name, size in data.items():
            if not re.fullmatch(r"[0-9a-f]{64}", name) or type(size) is not int or not 0 < size <= 8 << 20:
                raise ManagerError("stream.plan", "Invalid native block name or length")
        return data

    @staticmethod
    def _stat(path, *, directory=False):
        info = path.lstat()
        linked = stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
        right_type = stat.S_ISDIR(info.st_mode) if directory else stat.S_ISREG(info.st_mode) and info.st_nlink == 1
        if linked or not right_type:
            raise ManagerError("stream.file", "Linked or invalid block path", path=str(path))
        return info

    @staticmethod
    def _stamp(info):
        return info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns

    def _read(self, path, size, *, cached=False):
        self._stat(path.parent, directory=True)
        info = self._stat(path)
        if info.st_size != size:
            raise ManagerError("stream.length", "Unexpected block length", block=path.name)
        stamp = self._stamp(info)
        if cached and self.verified.get(path.name) == stamp:
            return
        # Read only one bounded block. Never copy from a re-opened source path.
        with path.open("rb") as src:
            if not os.path.samestat(info, os.fstat(src.fileno())):
                raise ManagerError("stream.file", "Block changed while opening", block=path.name)
            data = src.read(size + 1)
        if len(data) != size or digest(data) != path.name or self._stamp(self._stat(path)) != stamp:
            raise ManagerError("stream.digest", "Block missing, changed or corrupt", block=path.name)
        if cached:
            self._remember(path.name, stamp)
        return data

    def _remember(self, name, stamp):
        if len(self.verified) >= 65536:
            self.verified.pop(next(iter(self.verified)))
        self.verified[name] = stamp

    def verify_plan(self, plan, *, cancelled=None):
        if "streams" not in plan and any(key.startswith(("stream/", "vfs/")) for key in plan["lock"].get("resources", {})):
            raise ManagerError("stream.plan", "Native host does not expose required block lengths")
        self.ensure(plan.get("streams", {}), cancelled=cancelled)

    def ensure(self, lengths, *, origins=None, cancelled=None):
        if not self.lengths(lengths):
            return
        try:
            self._stat(self.path.parent, directory=True)
            if origins is not None:
                self.path.mkdir(exist_ok=True)
            self._stat(self.path, directory=True)
            for name, size in lengths.items():
                if cancelled and cancelled():
                    raise ManagerError("install.cancelled", "No installed index changed")
                dest = self.path / name
                if os.path.lexists(dest) or origins is None:
                    self._read(dest, size, cached=True)
                    continue
                for folder in origins[name]:
                    try:
                        data = self._read(folder / name, size)
                        break
                    except FileNotFoundError:
                        continue
                else:
                    raise ManagerError("stream.missing", "Missing external block", block=name)
                temp = self.path / (".incoming-" + uuid.uuid4().hex)
                try:
                    with temp.open("xb") as writer:
                        writer.write(data)
                        writer.flush()
                        os.fsync(writer.fileno())
                    os.replace(temp, dest)
                    self._remember(name, self._stamp(self._stat(dest)))
                finally:
                    temp.unlink(missing_ok=True)
        except FileNotFoundError as error:
            raise ManagerError("stream.missing", "Missing external block or store", path=error.filename) from error
        except OSError as error:
            raise ManagerError("stream.io", str(error)) from error



def _work_updates(state, staged):
    """Validate signed declarations before publishing any installed index."""
    existing=state.get("works", {})
    incoming={entry["id"]:(manifest, sha, key) for entry,manifest,_,sha,key in staged}
    for work_id,record in existing.items():
        members={p["id"] for p in record["current"]["packages"]}
        touched=members.intersection(incoming)
        if touched and touched!=members:
            raise ManagerError("work.incomplete", "Install all work members together", work=work_id)
        if touched and any(incoming[name][0].get("work",{}).get("id")!=work_id for name in members):
            raise ManagerError("work.declaration", "Cannot replace work members independently", work=work_id)
    declarations={}
    for package,(manifest,sha,key) in incoming.items():
        declaration=manifest.get("work")
        if declaration is None: continue
        if not isinstance(declaration,dict) or set(declaration)!={"id","name","members","families"}:
            raise ManagerError("work.declaration", "Invalid signed work declaration", package=package)
        work_id=identity(declaration.get("id")); members=declaration.get("members")
        if (not isinstance(members,list) or not members or len(members)>64 or
            any(not isinstance(name,str) for name in members) or len(set(members))!=len(members) or package not in members):
            raise ManagerError("work.declaration", "Invalid signed work members", package=package)
        for name in members: identity(name)
        if not isinstance(declaration.get("name"),str) or not isinstance(declaration.get("families"),list):
            raise ManagerError("work.declaration", "Invalid signed work metadata", package=package)
        if work_id in declarations and declarations[work_id]!=declaration:
            raise ManagerError("work.declaration", "Inconsistent signed work declarations", work=work_id)
        declarations[work_id]=declaration
    updates={}
    for work_id,declaration in declarations.items():
        ids=set(declaration["members"])
        if not ids.issubset(incoming): raise ManagerError("work.incomplete", "Install all work members together", work=work_id)
        rows=[incoming[name] for name in sorted(ids)]
        if any(manifest.get("work")!=declaration for manifest,_,_ in rows):
            raise ManagerError("work.declaration", "Work members disagree", work=work_id)
        versions={manifest.get("version") for manifest,_,_ in rows}; signers={key for _,_,key in rows}
        if len(versions)!=1 or len(signers)!=1: raise ManagerError("work.declaration", "Work version or signer differs", work=work_id)
        for other,record in existing.items():
            other_ids={p["id"] for p in record["current"]["packages"]}
            if other!=work_id and ids.intersection(other_ids): raise ManagerError("work.overlap", "Package belongs to another work", work=other)
            if other==work_id and ids!=other_ids: raise ManagerError("work.members", "Work upgrade must retain members", work=work_id)
        version=next(iter(versions))
        work={"id":work_id,"version":version,"packages":[{"id":name,"version":version,"sha256":incoming[name][1]} for name in sorted(ids)]}
        prior=existing.get(work_id)
        if prior and prior["current"]==work:
            updates[work_id]=prior  # repeated exact install must preserve rollback
        else:
            old={name:state["installed"].get(name) for name in ids}
            if prior and any(row is None for row in old.values()): raise ManagerError("work.incomplete", "Installed work is damaged", work=work_id)
            updates[work_id]={"current":work,"previous":{"work":prior["current"],"installed":old} if prior else None}
    return updates

class Manager:
    """Single-writer local store. GUI / engine management may call these methods.

    Caller controls trust approvals and provides versioned profiles. No private
    keys, game assets, saves or VM sessions are stored or modified here.
    """
    def __init__(self, directory, host):
        self.root = Path(directory).resolve()
        self.host = Path(host).resolve()
        self.root.mkdir(parents=True, exist_ok=True)
        for name in ("store", "cache", "downloads", "generations", "tasks"):
            (self.root / name).mkdir(exist_ok=True)
        self._blocks = _Blocks(self.root / "generations" / "store")

    @contextmanager
    def _writer(self):
        # OS releases the lock on process exit; file existence is not ownership.
        path = self.root / ".writer.lock"
        with path.open("a+b") as lock:
            lock.seek(0, os.SEEK_END)
            if lock.tell() == 0: lock.write(b"0"); lock.flush()
            lock.seek(0)
            try:
                if os.name == "nt":
                    import msvcrt
                    msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
                else:
                    import fcntl
                    fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError as error:
                raise ManagerError("store.busy", "Another manager is writing") from error
            try:
                yield
            finally:
                lock.seek(0)
                if os.name == "nt": msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)
                else: fcntl.flock(lock.fileno(), fcntl.LOCK_UN)

    def _state(self):
        return read(self.root / "state.json", {"authors": {}, "installed": {}, "active": None, "previous": None})

    def _call(self, *args):
        try:
            result = subprocess.run([str(self.host), *map(str, args)], capture_output=True,
                                    text=True, encoding="utf-8", timeout=120,
                                    creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            response = json.loads(result.stdout)
            if result.returncode or not response.get("ok"):
                raise ManagerError("host.rejected", "Host rejected request", cause=response.get("error"))
            return response["data"]
        except ManagerError:
            raise
        except (OSError, ValueError, subprocess.TimeoutExpired) as error:
            raise ManagerError("host.failed", str(error)) from error

    @single_writer
    def trust_author(self, author, prefix, public_key, *, replace=False):
        identity(author)
        prefixes = [prefix] if isinstance(prefix, str) else prefix
        if not isinstance(prefixes, list) or not prefixes or len(prefixes)>16:
            raise ManagerError("trust.invalid", "One or more prefixes required")
        for value in prefixes:
            if not isinstance(value, str) or not value.endswith("."):
                raise ManagerError("trust.invalid", "Prefix must end in dot")
            identity(value[:-1])
        prefixes = sorted(prefixes)
        if any(b.startswith(a) for i,a in enumerate(prefixes) for b in prefixes[i+1:]):
            raise ManagerError("trust.overlap", "Author prefixes overlap")
        if not isinstance(public_key, str) or not re.fullmatch(r"[0-9a-f]{64}", public_key):
            raise ManagerError("trust.invalid", "Expected lowercase Ed25519 public key")
        state = self._state(); old = state["authors"].get(author)
        record = {"prefixes": prefixes, "key": public_key}
        if old and old.get("packages"):
            if public_key != old["key"]:
                raise ManagerError("trust.changed", "An exact package pin cannot be rotated by changing a prefix")
            record["packages"] = old["packages"]
        for other in state["authors"].values():
            if other["key"] != public_key and any(owns(record, package) for package in other.get("packages", ())):
                raise ManagerError("trust.overlap", "Prefix conflicts with an exact package signer")
        if old and old != record and not replace:
            raise ManagerError("trust.changed", "Explicit approval required for changed author identity", author=author)
        if any(a != author and (prefix_value.startswith(existing) or existing.startswith(prefix_value))
               for a, v in state["authors"].items() for existing in v["prefixes"] for prefix_value in prefixes):
            raise ManagerError("trust.overlap", "Author prefixes overlap")
        state["authors"][author] = record
        atomic(self.root / "state.json", state)

    @staticmethod
    def _pin(state, author, package, public_key):
        identity(author)
        identity(package)
        if not isinstance(public_key, str) or not re.fullmatch(r"[0-9a-f]{64}", public_key):
            raise ManagerError("trust.invalid", "Expected lowercase Ed25519 public key")
        installed = state["installed"].get(package)
        if installed and installed["key"] != public_key:
            raise ManagerError("trust.changed", "Installed package has another signer", package=package)
        for other in state["authors"].values():
            if owns(other, package) and other["key"] != public_key:
                raise ManagerError("trust.changed", "Package signer conflicts with existing trust", package=package)
        record = state["authors"].setdefault(author, {"key": public_key, "prefixes": []})
        if record["key"] != public_key:
            raise ManagerError("trust.changed", "Author already has another key", author=author)
        record["packages"] = sorted(set(record.get("packages", ())) | {package})

    @single_writer
    def trust_package(self, author, package, public_key):
        """Pin only this exact ID, not the containing namespace."""
        state = self._state()
        self._pin(state, author, package, public_key)
        atomic(self.root / "state.json", state)

    @single_writer
    def export_documents(self, package, expected, destination):
        """An inactive but trusted package can provide standalone guides."""
        import mod_documents
        state = self._state()
        row = state["installed"].get(identity(package))
        if not row or row["sha256"] != expected or not re.fullmatch(r"[0-9a-f]{64}", expected):
            raise ManagerError("documents.changed", "安装包已变动，请重新选择。")
        author = state["authors"].get(row["author"])
        if not author or not owns(author, package) or author["key"] != row["key"]:
            raise ManagerError("documents.trust", "作者信任已变动。")
        archive = self.root / "store" / (expected + ".p4mod")
        if archive.resolve(strict=True) != archive or Path(destination).resolve().is_relative_to(self.root):
            raise ManagerError("documents.path", "资料包路径无效或目标在管理器库内。")
        with tempfile.TemporaryDirectory(dir=self.root) as folder:
            trust = Path(folder) / "trust.json"
            atomic(trust, {package: author["key"]})
            plan = self._call("documents", archive, trust)
        if plan["digest"] != expected or plan["id"] != package:
            raise ManagerError("documents.changed", "资料包与安装记录不符。")
        return mod_documents.write(archive, plan["files"], destination)

    @single_writer
    def install_collection(self, directory, chosen, approved_key):
        """Install exact selected local ports, not the APK built-in catalog."""
        import offline_collection
        return offline_collection.install(self, directory, chosen, approved_key)

    @single_writer
    def install_catalog(self, directory, trusted_keys):
        """Import a complete Android offline catalog against independent public keys.

        The directory is not a trust source. New stores select only the official
        base; imports never replace a running/planned configuration.
        """
        directory = Path(directory).resolve(strict=True)
        catalog = read(directory / "index.json", {})
        records = catalog.get("packages")
        if (catalog.get("base") != "pal4.base" or not isinstance(records, list)
                or not 1 <= len(records) <= 512 or not isinstance(trusted_keys, dict)):
            raise ManagerError("catalog.invalid", "Expected a signed offline PAL4 catalog")
        state = self._state()
        entries, authors = [], set()
        library = directory / "packages"
        if library.resolve() != library:
            raise ManagerError("catalog.invalid", "Package library must not be a link")
        for row in records:
            if not isinstance(row, dict):
                raise ManagerError("catalog.invalid", "Expected a package entry")
            package = identity(row.get("id"))
            key = trusted_keys.get(package)
            if not isinstance(key, str) or not key or key != row.get("key"):
                raise ManagerError("trust.unknown", "Catalog signer not independently approved", package=package)
            author = next((name for name, info in state["authors"].items() if owns(info, package)), "offline." + key)
            self._pin(state, author, package, key)
            path = library / (package + ".p4mod")
            if (path.resolve() != path or not path.is_file() or path.stat().st_size != row.get("size")
                    or not re.fullmatch(r"[0-9a-f]{64}", str(row.get("sha256")))
                    or not isinstance(row.get("version"), str) or not row["version"]):
                raise ManagerError("catalog.invalid", "Invalid offline package entry", package=package)
            authors.add(author)
            entries.append({"author": author, "id": package, "path": path, "sha256": row["sha256"],
                            "version": row["version"], "source": "offline:" + str(directory)})
        if not any(e["id"] == "pal4.base" for e in entries):
            raise ManagerError("catalog.invalid", "Missing official base")
        self._install_batch(state, entries, approved_authors=authors)
        if not state["active"]:
            candidate = self._preview(state, {"base": "pal4.base", "enabled": []})
            state["active"] = Path(candidate["root"]).name
        atomic(self.root / "state.json", state)
        return self.status()

    @single_writer
    def cache_catalog(self, author, source, document):
        identity(author)
        registered = self._state()["authors"].get(author)
        if not registered:
            raise ManagerError("trust.unknown", "Author is not trusted", author=author)
        if not isinstance(document, dict) or not isinstance(document.get("entries"), list):
            raise ManagerError("catalog.invalid", "Expected entries array")
        seen = set()
        for entry in document["entries"]:
            if not isinstance(entry, dict): raise ManagerError("catalog.invalid", "Entry must be an object")
            package = identity(entry.get("id"))
            if package in seen or not owns(registered, package):
                raise ManagerError("catalog.invalid", "Duplicate or foreign package ID", package=package)
            if entry.get("stability") not in (None, "stable", "development", "experimental"):
                raise ManagerError("catalog.invalid", "Invalid stability", package=package)
            seen.add(package)
        # Preserve author metadata verbatim; it is discovery, not package trust.
        cache = {"source": source, "fetchedAt": int(time.time()), "document": document}
        atomic(self.root / "cache" / (author + ".json"), cache)
        return cache

    def catalog(self, author):
        identity(author)
        path = self.root / "cache" / (author + ".json")
        if not path.exists(): raise ManagerError("catalog.missing", "No cached author directory", author=author)
        return read(path, {})

    def signed_feed(self, author, raw, signature):
        """Validate exact detached signed bytes before treating a feed as input."""
        identity(author)
        registered = self._state()["authors"].get(author)
        if not registered: raise ManagerError("trust.unknown", "Author is not trusted")
        if not isinstance(raw, bytes) or len(raw) > 1024 * 1024 or not isinstance(signature, bytes) or len(signature) != 64:
            raise ManagerError("feed.invalid", "Invalid signed feed size")
        try:
            verified = subprocess.run(["node", str(Path(__file__).with_name("verify.cjs")), registered["key"], signature.hex()],
                                      input=raw, capture_output=True, timeout=30,
                                      creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        except (OSError, subprocess.TimeoutExpired) as error:
            raise ManagerError("feed.verify", str(error)) from error
        if verified.returncode: raise ManagerError("feed.signature", "Feed signature invalid")
        try:
            def unique(pairs):
                obj = dict(pairs)
                if len(obj) != len(pairs): raise ValueError("duplicate member")
                return obj
            feed = json.loads(raw, object_pairs_hook=unique)
            package = identity(feed["id"])
            if not owns(registered, package) or not isinstance(feed["version"], str): raise ValueError("identity")
            if not re.fullmatch(r"[0-9a-f]{64}", feed["sha256"]) or not isinstance(feed["size"], int) or feed["size"] <= 0: raise ValueError("integrity")
            if not isinstance(feed["url"], str) or not feed["url"].startswith("https://"): raise ValueError("url")
            return feed
        except (ValueError, KeyError, TypeError) as error:
            raise ManagerError("feed.invalid", str(error)) from error

    def refresh_catalog(self, author, url):
        """On failure keep existing cached author directory; report the error."""
        if not url.startswith("https://"): raise ManagerError("catalog.url", "HTTPS required")
        try:
            with urllib.request.urlopen(url, timeout=30) as response:
                if not response.geturl().lower().startswith("https://"): raise ManagerError("catalog.url", "HTTPS redirect required")
                raw = response.read(1024 * 1024 + 1)
            if len(raw) > 1024 * 1024: raise ManagerError("catalog.invalid", "Directory too large")
            return self.cache_catalog(author, url, json.loads(raw))
        except (OSError, ValueError, urllib.error.URLError) as error:
            raise ManagerError("catalog.offline", str(error), cached=(self.root / "cache" / (identity(author) + ".json")).exists()) from error

    def task(self, task_id):
        identity(task_id)
        return read(self.root / "tasks" / (task_id + ".json"), None)

    @single_writer
    def recover(self):
        """Mark abandoned in-flight tasks, retain partial downloads and stages."""
        interrupted = []
        for path in sorted((self.root / "tasks").glob("*.json")):
            task = read(path, {})
            if task.get("state") == "downloading":
                partial = self.root / "downloads" / (task["sha256"] + ".part")
                task["state"] = "interrupted"
                task["bytes"] = partial.stat().st_size if partial.exists() else 0
                atomic(path, task); interrupted.append(task["id"])
        stages = sorted(p.name for p in (self.root / "generations").glob("stage-*") if p.is_dir())
        return {"interrupted": interrupted, "unpublishedStages": stages, "active": self._state()["active"]}

    @single_writer
    def download_task(self, task_id, url, expected_sha256, size, *, progress=None, cancelled=None):
        identity(task_id)
        path = self.root / "tasks" / (task_id + ".json")
        prior = read(path, None)
        task = {"id": task_id, "url": url, "sha256": expected_sha256, "size": size, "state": "downloading", "bytes": 0}
        if prior and any(prior.get(k) != task[k] for k in ("url", "sha256", "size")):
            raise ManagerError("task.conflict", "Task identity differs from stored download")
        atomic(path, task)
        def on_progress(done, total):
            task["bytes"] = done; atomic(path, task)
            if progress: progress(done, total)
        try:
            file = self.download(url, expected_sha256, size, progress=on_progress, cancelled=cancelled)
            task.update(state="ready", bytes=size, path=str(file)); atomic(path, task)
            return file
        except ManagerError as error:
            partial = self.root / "downloads" / (expected_sha256 + ".part")
            task.update(state="paused" if error.diagnostic["code"] == "download.cancelled" else "failed",
                        bytes=partial.stat().st_size if partial.exists() else 0,
                        error=error.diagnostic)
            atomic(path, task)
            raise

    def install_signed_batch(self, requests, profile, *, approved_authors=(), progress=None, cancelled=None,
                             dependency_provider=None):
        """Verify signed feed snapshots, resume downloads, then commit one batch.

        The caller supplies the complete desired dependency set; native plan is
        the authority and rejects a missing or incompatible dependency.
        """
        verified = []
        block_indexes = {}
        for request in requests:
            author = identity(request["author"])
            feed = self.signed_feed(author, request["feed"], request["signature"])
            if request.get("id") and request["id"] != feed["id"]:
                raise ManagerError("feed.identity", "Requested ID differs from signed feed")
            mismatch = {}
            for field in ("version", "size"):
                catalog_value = request.get("catalog", {}).get(field)
                if catalog_value is not None and catalog_value != feed[field]:
                    mismatch[field] = {"catalog": catalog_value, "feed": feed[field]}
            verified.append((author, feed, mismatch))
            if "blockIndex" in request: block_indexes[feed["id"]]=request["blockIndex"]
        authors = {a for a, _, _ in verified}
        if len(authors)>1 and not authors.issubset(set(approved_authors)):
            raise ManagerError("install.approval", "Cross-author batch requires explicit author approvals", authors=sorted(authors))
        entries = []; seen = set(); selected_authors = set(authors); index = 0
        while index < len(verified):
            author, feed, mismatch = verified[index]
            if feed["id"] in seen:
                raise ManagerError("install.duplicate", "Duplicate dependency or feed", package=feed["id"])
            seen.add(feed["id"])
            task_id = "download-" + feed["sha256"][:40]
            callback = (lambda done, total, index=index: progress(index, len(verified), done, total)) if progress else None
            path = self.download_task(task_id, feed["url"], feed["sha256"], feed["size"],
                                      progress=callback, cancelled=cancelled)
            if feed["id"] in block_indexes:
                from block_distribution import repair
                block_index=block_indexes[feed["id"]]
                if not isinstance(block_index,dict) or set(block_index)!={"raw","signature"}:
                    raise ManagerError("stream.index","Expected signed block index")
                repair(self,author,path,block_index["raw"],block_index["signature"],cancelled=cancelled)
            entries.append({"author": author, "id": feed["id"], "version": feed["version"],
                            "sha256": feed["sha256"], "path": path, "source": feed["url"], "mismatch": mismatch})
            if dependency_provider:
                registered = self._state()["authors"][author]
                with tempfile.TemporaryDirectory(dir=self.root) as temp:
                    trust = Path(temp) / "trust.json"; atomic(trust, {feed["id"]: registered["key"]})
                    manifest = self._call("inspect", path, trust)
                if manifest.get("id") != feed["id"] or manifest.get("version") != feed["version"]:
                    raise ManagerError("install.identity", "Feed and verified package differ", package=feed["id"])
                for dep in manifest.get("requires", {}).get("packages", {}):
                    if dep in seen or any(item[1]["id"] == dep for item in verified): continue
                    request = dependency_provider(dep)
                    if request is None and dep in self._state()["installed"]: continue
                    if not isinstance(request, dict): raise ManagerError("dependency.missing", "No dependency source", package=dep)
                    dep_author = identity(request["author"])
                    if dep_author not in selected_authors and dep_author not in set(approved_authors):
                        raise ManagerError("install.approval", "Dependency author needs explicit approval", authors=[dep_author], package=dep)
                    dep_feed = self.signed_feed(dep_author, request["feed"], request["signature"])
                    if dep_feed["id"] != dep: raise ManagerError("feed.identity", "Dependency source ID differs", package=dep)
                    if "blockIndex" in request: block_indexes[dep]=request["blockIndex"]
                    selected_authors.add(dep_author); verified.append((dep_author, dep_feed, {}))
            index += 1
        installed = self.install_batch(entries, approved_authors=approved_authors,
                                       cancelled=cancelled, validate_profile=profile)
        return {"installed": installed, "mismatches": {e["id"]: e["mismatch"] for e in entries if e["mismatch"]},
                "activated": False}

    def download(self, url, expected_sha256, size, *, progress=None, cancelled=None):
        if not url.startswith("https://") or not re.fullmatch(r"[0-9a-f]{64}", expected_sha256) or not isinstance(size, int) or size <= 0:
            raise ManagerError("download.invalid", "HTTPS, positive size and SHA-256 required")
        path = self.root / "downloads" / (expected_sha256 + ".part")
        offset = path.stat().st_size if path.exists() else 0
        if offset > size: path.unlink(); offset = 0
        if offset == size:
            if file_digest(path) == expected_sha256: return path
            path.unlink(); offset = 0
        if shutil.disk_usage(self.root).free < size - offset:
            raise ManagerError("download.space", "Insufficient download space", required=size-offset)
        try:
            request = urllib.request.Request(url, headers={"Range": f"bytes={offset}-"} if offset else {})
            response = urllib.request.urlopen(request, timeout=30)
            if offset and (response.status != 206 or not response.headers.get("Content-Range", "").startswith(f"bytes {offset}-")):
                response.close(); offset = 0
                response = urllib.request.urlopen(urllib.request.Request(url), timeout=30)
            with response:
                if response.geturl().lower().startswith("https://") is False:
                    raise ManagerError("download.redirect", "Redirect to non-HTTPS rejected")
                with path.open("ab" if offset else "wb") as out:
                    while True:
                        if cancelled and cancelled(): raise ManagerError("download.cancelled", "Download paused or cancelled", bytes=out.tell())
                        block = response.read(1024 * 1024)
                        if not block: break
                        out.write(block)
                        if out.tell() > size: raise ManagerError("download.size", "Download exceeds declared size")
                        if progress: progress(out.tell(), size)
            if path.stat().st_size != size or file_digest(path) != expected_sha256:
                path.unlink(missing_ok=True)
                raise ManagerError("download.integrity", "Downloaded file does not match expected size/hash")
            return path
        except (OSError, urllib.error.URLError) as error:
            raise ManagerError("download.failed", str(error), partial=str(path)) from error

    @single_writer
    def install_batch(self, entries, *, progress=None, cancelled=None, approved_authors=(), validate_profile=None):
        """Verify all local packages before one installed-index update; never enable."""
        state = self._state()
        self._install_batch(state, entries, progress=progress, cancelled=cancelled,
                            approved_authors=approved_authors, validate_profile=validate_profile)
        atomic(self.root / "state.json", state)
        return state["installed"]

    def _install_batch(self, state, entries, *, progress=None, cancelled=None, approved_authors=(), validate_profile=None):
        if not entries: raise ManagerError("install.empty", "No packages supplied")
        staged = []
        blocks, origins = {}, {}
        authors = {identity(entry["author"]) for entry in entries}
        if len(authors) > 1 and not authors.issubset(set(approved_authors)):
            raise ManagerError("install.approval", "Cross-author batch requires explicit author approvals", authors=sorted(authors))
        for index, entry in enumerate(entries):
            if cancelled and cancelled(): raise ManagerError("install.cancelled", "No installed index changed")
            author = identity(entry["author"]); package = identity(entry["id"])
            registered = state["authors"].get(author)
            if not registered or not owns(registered, package):
                raise ManagerError("trust.unknown", "Package author or prefix is not trusted", package=package)
            source = Path(entry["path"]).resolve(strict=True)
            if source.stat().st_size > 64 * 1024 * 1024:
                raise ManagerError("install.size", "Package exceeds host size limit", package=package)
            data = source.read_bytes(); content_hash = digest(data)
            if entry.get("sha256") and entry["sha256"] != content_hash:
                raise ManagerError("install.integrity", "Package hash mismatch", package=package)
            with tempfile.TemporaryDirectory(dir=self.root) as temp:
                trust = Path(temp) / "trust.json"; trust.write_bytes(encoded({package: registered["key"]}))
                checked = Path(temp) / "checked.p4mod"; checked.write_bytes(data)
                manifest = self._call("inspect", checked, trust)
                if any(key.startswith(("stream/", "vfs/")) for key in manifest.get("resources", {})):
                    sizes = self._blocks.lengths(self._call("stream-plan", checked, trust))
                    origin = Path(entry.get("store", source.parent / "store")).absolute()
                    for name, size in sizes.items():
                        if blocks.setdefault(name, size) != size:
                            raise ManagerError("stream.length", "Inconsistent block lengths", block=name)
                        origins.setdefault(name, set()).add(origin)
            if manifest.get("id") != package or not isinstance(manifest.get("version"), str):
                raise ManagerError("install.identity", "Verified package identity differs", package=package)
            if entry.get("version") and entry["version"] != manifest["version"]:
                raise ManagerError("install.version", "Feed and verified package version differ", package=package)
            if "collection" in entry:
                import offline_collection
                offline_collection.inspected(entry["collection"], manifest)

            previous = state["installed"].get(package)
            if previous and previous["version"] == manifest["version"] and previous["sha256"] != content_hash:
                raise ManagerError("install.version", "Published version has different bytes", package=package)
            active_profile = read(self.root / "generations" / state["active"] / "profile.json", {}) if state.get("active") else {}
            is_base = previous and (previous.get("role") == "base" or active_profile.get("base") == package)
            if is_base and previous["sha256"] != content_hash:
                if manifest.get("role") != "base" or release_version(manifest["version"]) <= release_version(previous["version"]):
                    raise ManagerError("base.version", "Base update must be a strictly newer release; use explicit rollback", package=package)
            staged.append((entry, manifest, data, content_hash, registered["key"]))
            if progress: progress(index + 1, len(entries))
        if len({item[0]["id"] for item in staged}) != len(staged):
            raise ManagerError("install.duplicate", "Duplicate package in batch")
        # Older stores may predate work registration. Inspect touched installed
        # packages rather than letting an upgrade erase their signed grouping.
        registered={p["id"] for row in state.get("works",{}).values() for p in row["current"]["packages"]}
        incoming_ids={entry["id"] for entry,_,_,_,_ in staged}
        for entry,manifest,_,_,_ in staged:
            name=entry["id"]; prior=state["installed"].get(name)
            if not prior or name in registered: continue
            with tempfile.TemporaryDirectory(dir=self.root) as temp:
                trust=Path(temp)/"trust.json";atomic(trust,{name:prior["key"]})
                old=self._call("inspect",self.root/"store"/(prior["sha256"]+".p4mod"),trust)
            declaration=old.get("work")
            if declaration is not None:
                if not isinstance(declaration,dict) or not isinstance(declaration.get("members"),list):
                    raise ManagerError("work.declaration","Installed work declaration is invalid",package=name)
                if not set(declaration["members"]).issubset(incoming_ids) or manifest.get("work")!=declaration:
                    raise ManagerError("work.incomplete","Legacy installed work must be replaced as a complete group",package=name)
        work_updates = _work_updates(state, staged)
        if cancelled and cancelled(): raise ManagerError("install.cancelled", "No installed index changed")
        needed = sum(len(data) for _, _, data, content_hash, _ in staged
                     if not (self.root / "store" / (content_hash + ".p4mod")).exists())
        needed += sum(size for name, size in blocks.items() if not os.path.lexists(self._blocks.path / name))
        if shutil.disk_usage(self.root).free < needed:
            raise ManagerError("install.space", "Insufficient store space", required=needed)
        self._blocks.ensure(blocks, origins=origins, cancelled=cancelled)
        active = state.get("active")
        if active or validate_profile is not None:
            generation = self.root / "generations" / active if active else None
            active_lock = read(generation / "lock.json", {}) if generation else {}
            active_ids = set(active_lock.get("order", []))
            if validate_profile is not None or active_ids.intersection(item[0]["id"] for item in staged):
                # Verify the entire new active graph with native resolver before
                # updating the installed index; enabled/disabled state is unchanged.
                with tempfile.TemporaryDirectory(dir=self.root) as temp:
                    root = Path(temp); library = root / "library"; library.mkdir()
                    versions = dict(state["installed"])
                    for entry, manifest, data, content_hash, key in staged:
                        versions[entry["id"]] = {"sha256": content_hash, "key": key}
                    incoming = {e["id"]: data for e, _, data, _, _ in staged}
                    trust = {}
                    selected = validate_profile if validate_profile is not None else read(generation / "profile.json", {})
                    for package, record in select_installed(versions, selected).items():
                        data = incoming.get(package)
                        if data is None: data = (self.root / "store" / (record["sha256"] + ".p4mod")).read_bytes()
                        if digest(data) != record["sha256"]: raise ManagerError("store.corrupt", "Stored package hash differs")
                        (library / (package + ".p4mod")).write_bytes(data); trust[package] = record["key"]
                    atomic(root / "trust.json", trust)
                    if validate_profile is not None:
                        atomic(root / "profile.json", validate_profile); selected_profile = root / "profile.json"
                    else: selected_profile = generation / "profile.json"
                    args = ["plan", library, root / "trust.json", selected_profile]
                    if generation: args.append(generation / "lock.json")
                    plan = self._call(*args)
                    self._blocks.verify_plan(plan, cancelled=cancelled)
        if cancelled and cancelled(): raise ManagerError("install.cancelled", "No installed index changed")
        new = dict(state["installed"])
        for entry, manifest, data, content_hash, key in staged:
            path = self.root / "store" / (content_hash + ".p4mod")
            if path.exists() and digest(path.read_bytes()) != content_hash:
                raise ManagerError("store.corrupt", "Existing content-addressed package is corrupt")
            if not path.exists():
                temp = path.with_suffix(".tmp-" + uuid.uuid4().hex)
                try:
                    temp.write_bytes(data); os.replace(temp, path)
                finally: temp.unlink(missing_ok=True)
            new[entry["id"]] = {"author": entry["author"], "version": manifest["version"],
                                "sha256": content_hash, "key": key, "source": entry.get("source", ""),
                                "role": manifest.get("role", "extension")}
            if "collection" in entry:
                new[entry["id"]]["origin"] = manifest["origin"]
                new[entry["id"]]["name"] = manifest["name"]
                new[entry["id"]]["authorCredit"] = manifest["author"]

        state["installed"] = new
        if work_updates: state.setdefault("works", {}).update(work_updates)

    @single_writer
    def uninstall(self, package):
        """Remove index only; protect active/shared dependencies and user data."""
        identity(package); state = self._state()
        if package not in state["installed"]: raise ManagerError("uninstall.missing", "Package not installed")
        for work_id, record in state.get("works", {}).items():
            if package in {p["id"] for p in record["current"]["packages"]}:
                raise ManagerError("work.member", "Uninstall the complete work instead", package=package, work=work_id)
        # Also protect a signed work imported by an older manager that did not
        # yet record the work index.
        record=state["installed"][package]
        with tempfile.TemporaryDirectory(dir=self.root) as temp:
            trust=Path(temp)/"trust.json";atomic(trust,{package:record["key"]})
            manifest=self._call("inspect",self.root/"store"/(record["sha256"]+".p4mod"),trust)
        if manifest.get("work") is not None:
            raise ManagerError("work.member", "Uninstall the complete signed work instead", package=package)
        if state["active"]:
            lock = read(self.root / "generations" / state["active"] / "lock.json", {})
            if package in lock.get("order", []):
                raise ManagerError("uninstall.active", "Package is used by active configuration", package=package)
        for other, row in state["installed"].items():
            if other == package: continue
            with tempfile.TemporaryDirectory(dir=self.root) as temp:
                trust = Path(temp) / "trust.json"; atomic(trust, {other: row["key"]})
                manifest = self._call("inspect", self.root / "store" / (row["sha256"] + ".p4mod"), trust)
            if package in manifest.get("requires", {}).get("packages", {}):
                raise ManagerError("uninstall.required", "Another installed package requires this package", package=package, dependent=other)
        del state["installed"][package]
        atomic(self.root / "state.json", state)
        return {"removed": package, "retainedContent": True, "retainedUserData": True}

    def preview(self, profile, *, previous=None):
        """Resolve a candidate using the native resolver; does not activate it."""
        return self._preview(self._state(), profile, previous=previous)

    def _preview(self, state, profile, *, previous=None):
        installed = select_installed(state["installed"], profile)
        generation = self.root / "generations" / ("stage-" + uuid.uuid4().hex)
        generation.mkdir(); library = generation / "library"; library.mkdir()
        try:
            trust = {}
            for package, entry in sorted(installed.items()):
                source = self.root / "store" / (entry["sha256"] + ".p4mod")
                if not source.is_file() or digest(source.read_bytes()) != entry["sha256"]:
                    raise ManagerError("store.corrupt", "Installed package missing or corrupt", package=package)
                shutil.copyfile(source, library / (package + ".p4mod")); trust[package] = entry["key"]
            atomic(generation / "trust.json", trust); atomic(generation / "profile.json", profile)
            atomic(generation / "installed.json", installed)
            args = ["plan", library, generation / "trust.json", generation / "profile.json"]
            if previous is not None:
                atomic(generation / "previous.json", previous); args.append(generation / "previous.json")
            plan = self._call(*args)
            self._blocks.verify_plan(plan)
            atomic(generation / "lock.json", plan["lock"])
            atomic(generation / "plan.json", plan)
            final = self.root / "generations" / ("candidate-" + uuid.uuid4().hex)
            generation.rename(final)
            return {"root": str(final), "plan": plan, "installed": installed}
        except Exception:
            if generation.exists(): shutil.rmtree(generation)
            raise

    @single_writer
    def preview_live_settings(self, proposal):
        """Validate all authors against one exact, signed active snapshot."""
        state=self._state(); active=state.get("active")
        if not active: raise ManagerError("live.inactive", "No active configuration")
        root=self.root/"generations"/active
        profile=read(root/"profile.json",None); lock=read(root/"lock.json",None)
        installed=read(root/"installed.json",None)
        if not isinstance(proposal,dict) or set(proposal)!={"schema","lock","owners","revision"} or proposal["schema"]!=1:
            raise ManagerError("live.invalid", "Invalid live settings request")
        if proposal["lock"]!=lock: raise ManagerError("live.stale", "Active lock changed")
        if not isinstance(proposal["revision"],str) or not re.fullmatch(r"[0-9a-f]{32}",proposal["revision"]):
            raise ManagerError("live.invalid", "Invalid proposal revision")
        owners=proposal["owners"]
        if not isinstance(owners,dict) or not 1<=len(owners)<=64:
            raise ManagerError("live.invalid", "Expected bounded setting authors")
        self._verify_generation(root,installed)
        proposed=json.loads(json.dumps(profile))
        with tempfile.TemporaryDirectory(dir=self.root) as temp:
            trust=Path(temp)/"trust.json"
            for owner,record in owners.items():
                identity(owner)
                if not isinstance(record,dict) or set(record)!={"digest","edits","revision"} or not isinstance(record["revision"],str) or not re.fullmatch(r"[0-9a-f]{32}",record["revision"]):
                    raise ManagerError("live.invalid", "Invalid author revision",package=owner)
                edits=record["edits"]
                if not isinstance(edits,dict) or not 1<=len(edits)<=64:
                    raise ManagerError("live.invalid", "Expected bounded setting changes",package=owner)
                row=installed.get(owner) if isinstance(installed,dict) else None
                if not row or row.get("sha256")!=record["digest"] or state["installed"].get(owner)!=row:
                    raise ManagerError("live.identity", "Active signed package changed",package=owner)
                atomic(trust,{owner:row["key"]})
                manifest=self._call("inspect",root/"library"/(owner+".p4mod"),trust)
                specs=manifest.get("settings",{})
                for key in edits:
                    if not isinstance(key,str) or not isinstance(specs.get(key),dict) or specs[key].get("live") is not True:
                        raise ManagerError("live.permission", "Setting is not declared live",package=owner,field=str(key))
                proposed.setdefault("settings",{}).setdefault(owner,{}).update(edits)
        candidate=self._preview(state,proposed,previous=lock)
        before=dict(lock);after=dict(candidate["plan"]["lock"])
        before.pop("settings",None);after.pop("settings",None)
        if before!=after: raise ManagerError("live.graph", "Live update changes the locked graph")
        candidate["expectedActive"]=active
        candidate["proposalRevision"]=proposal["revision"]
        return candidate

    @single_writer
    def activate(self, candidate):
        """Publish a resolver-verified config lock; runtime loading is separate."""
        state = self._state()
        if state.get("binding"):
            raise ManagerError("engine.bound", "Use bind_engine to change a bound profile")
        if state.get("active"):
            live_root=self.root/"generations"/state["active"]
            pending=live_root/"live-settings.json"
            if os.path.lexists(pending) or "proposalRevision" in candidate:
                from live_proposals import guarded
                if not os.path.lexists(pending) or not guarded(live_root,candidate.get("proposalRevision")):
                    raise ManagerError("live.pending", "Commit pending settings through the locked merge API")
        if "expectedActive" in candidate and candidate["expectedActive"] != state["active"]:
            raise ManagerError("live.stale", "Active configuration changed after preview")
        root, plan = self._validate_candidate(state, candidate)
        state["previous"] = state["active"]; state["active"] = root.name
        atomic(self.root / "state.json", state)
        return {"planned": root.name, "lockSha256": plan["lockSha256"], "runtimeLoaded": False}

    def _validate_candidate(self, state, candidate):
        root = Path(candidate["root"]).resolve(strict=True)
        if root.parent != (self.root / "generations").resolve() or not root.name.startswith("candidate-"):
            raise ManagerError("candidate.invalid", "Candidate is not managed by this store")
        installed = select_installed(state["installed"], read(root / "profile.json", {}))
        if candidate.get("installed") != installed:
            raise ManagerError("candidate.stale", "Installed packages changed after preview")
        self._verify_generation(root, installed)
        args = ["plan", root / "library", root / "trust.json", root / "profile.json"]
        if (root / "previous.json").exists(): args.append(root / "previous.json")
        plan = self._call(*args)
        self._blocks.verify_plan(plan)
        if plan["lockSha256"] != candidate["plan"]["lockSha256"] or plan["lock"] != read(root / "lock.json", None):
            raise ManagerError("candidate.changed", "Candidate no longer matches preview")
        return root, plan

    @single_writer
    def rollback(self):
        state = self._state()
        if state.get("binding"):
            raise ManagerError("engine.bound", "Use rollback_engine to restore the full binding")
        if state.get("active") and os.path.lexists(self.root/"generations"/state["active"]/"live-settings.json"):
            raise ManagerError("live.pending", "Merge or inspect the game's live settings first")
        if not state["previous"]: raise ManagerError("rollback.missing", "No previous configuration")
        root = self.root / "generations" / state["previous"]
        self._verify_generation(root, read(root / "installed.json", {}))
        args = ["plan", root / "library", root / "trust.json", root / "profile.json"]
        if (root / "previous.json").exists(): args.append(root / "previous.json")
        plan = self._call(*args)
        self._blocks.verify_plan(plan)
        if plan["lock"] != read(root / "lock.json", None):
            raise ManagerError("rollback.invalid", "Previous configuration does not resolve identically")
        state["active"], state["previous"] = state["previous"], state["active"]
        atomic(self.root / "state.json", state)
        return {"planned": state["active"], "runtimeLoaded": False}

    @single_writer
    def rollback_base(self):
        """Atomically restore a previous base generation and its installed index."""
        state=self._state()
        if state.get("active") and os.path.lexists(self.root/"generations"/state["active"]/"live-settings.json"):
            raise ManagerError("live.pending", "Merge or inspect the game's live settings first")
        if state.get("binding"):
            raise ManagerError("base.binding", "Unbind engine before base rollback")
        if not state.get("active") or not state.get("previous"):
            raise ManagerError("rollback.missing", "No previous configuration")
        current=self.root/"generations"/state["active"]
        prior=self.root/"generations"/state["previous"]
        current_profile=read(current/"profile.json",{}); old_profile=read(prior/"profile.json",{})
        package=current_profile.get("base")
        if not package or old_profile.get("base") != package:
            raise ManagerError("base.rollback", "Previous generation has a different base")
        current_rows=read(current/"installed.json",{}); old_rows=read(prior/"installed.json",{})
        if package not in current_rows or package not in old_rows or state["installed"].get(package)!=current_rows[package]:
            raise ManagerError("base.rollback", "Installed base changed since the active generation")
        if current_rows[package]["sha256"] == old_rows[package]["sha256"]:
            raise ManagerError("base.rollback", "No previous base revision")
        self._verify_generation(prior,old_rows)
        args=["plan",prior/"library",prior/"trust.json",prior/"profile.json"]
        if (prior/"previous.json").exists(): args.append(prior/"previous.json")
        plan=self._call(*args); self._blocks.verify_plan(plan)
        if plan["lock"] != read(prior/"lock.json",None):
            raise ManagerError("rollback.invalid", "Previous configuration does not resolve identically")
        state["installed"][package]=old_rows[package]
        state["active"],state["previous"]=state["previous"],state["active"]
        atomic(self.root/"state.json",state)
        return {"planned":state["active"],"package":package,"version":old_rows[package]["version"]}

    def _verify_generation(self, root, installed):
        if read(root / "installed.json", None) != installed:
            raise ManagerError("candidate.changed", "Installed snapshot differs")
        authors = self._state()["authors"]
        for package, row in installed.items():
            owner = authors.get(row["author"])
            if not owner or row["key"] != owner["key"] or not owns(owner, package):
                raise ManagerError("trust.changed", "Configuration signer no longer trusted", package=package)
        expected_trust = {package: row["key"] for package, row in installed.items()}
        if read(root / "trust.json", None) != expected_trust:
            raise ManagerError("candidate.changed", "Candidate trust differs")
        library = root / "library"
        if {p.name for p in library.iterdir()} != {package + ".p4mod" for package in installed}:
            raise ManagerError("candidate.changed", "Candidate package set differs")
        for package, row in installed.items():
            path = library / (package + ".p4mod")
            if path.is_symlink() or not path.is_file() or digest(path.read_bytes()) != row["sha256"]:
                raise ManagerError("candidate.changed", "Candidate package bytes differ", package=package)

    def status(self):
        state = self._state()
        return {"installed": state["installed"], "planned": state["active"], "binding": state.get("binding"),
                "runtimeLoaded": None, "note": "Runtime status requires a live host session"}
