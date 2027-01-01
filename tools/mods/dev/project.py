"""Private S3 author workspace; builds immutable signed candidate roots."""
import difflib
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import uuid

TOOLS = Path(__file__).resolve().parents[1]
TEMPLATES = TOOLS / "combat"
PACKAGES = ("pal4.base", "demo.power", "demo.cap")
TARGET = "pal4.base/physical::physical.magnitude(f32)->f32"


class ProjectError(Exception):
    def __init__(self, code, message, **details):
        self.diagnostic = {"code": code, "message": message, **details}
        super().__init__(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def tree_hash(root, exclude=()):
    digest = hashlib.sha256()
    for path in sorted(root.rglob("*")):
        if path.is_symlink() or (hasattr(path, "is_junction") and path.is_junction()):
            raise ValueError("links in immutable tree")
        if path.is_file():
            name = path.relative_to(root).as_posix()
            if name in exclude: continue
            data = path.read_bytes(); encoded = name.encode("utf-8")
            digest.update(len(encoded).to_bytes(4, "big") + encoded + len(data).to_bytes(8, "big") + data)
    return digest.hexdigest()


def native_handlers(manifest):
    """Ephemeral native routes are recreated by the VM's signed apply transaction."""
    rows = manifest.get("hooks")
    if not isinstance(rows, list):
        return set()
    route = re.compile(r"@engine/native::[a-f0-9]{16}\.(?:arg\d+|enter|exit|replace|result|frame)\(i32\)->i32")
    native = [row for row in rows if isinstance(row,dict) and route.fullmatch(row.get("target",""))
              and re.fullmatch("[a-f0-9]{64}",row.get("fingerprint",""))
              and re.fullmatch("[A-Za-z_][A-Za-z0-9_]*",row.get("handler",""))]
    if native:
        manifest["hooks"] = [row for row in rows if row not in native]
        if not manifest["hooks"]:
            del manifest["hooks"]
    return {row["handler"] for row in native}


def c_without_routes(text, handlers):
    # Only permit standalone generated int(int) exports. Never ignore globals,
    # persistent C locals, preprocessor changes or a different function ABI.
    for handler in handlers:
        pattern = r"(?m)^int\s+" + handler + r"\s*\(\s*int\s+\w+\s*\)\s*\{([^{}]*(?:\{[^{}]*\}[^{}]*)*)\}"
        def strip(match):
            return match.group() if re.search(r"#|\b(?:static|extern)\b",match[1]) else ""
        text = re.sub(pattern,strip,text)
    return text.rstrip()


def structure(root, packages=PACKAGES):
    """Conservative textual structural fingerprint; not an AST proof."""
    result = {}
    for name in packages:
        base = root / name
        manifest = json.loads((base / "mod.json").read_text("utf-8"))
        native = native_handlers(manifest)
        for setting in manifest.get("settings", {}).values():
            if isinstance(setting, dict): setting.pop("default", None)
        result[name + "/mod.json"] = manifest
        for path in sorted(base.rglob("*")):
            if not path.is_file() or path.name == "mod.json": continue
            key = path.relative_to(root).as_posix()
            relative = path.relative_to(base).as_posix()
            refs = [k for k,v in manifest.get("resources",{}).items() if v==relative]
            resource = refs[0] if refs else ""
            if any(k.startswith("render/pass/") for k in refs):
                # A shader shared with a script/other resource must remain cold.
                if (not all(k.startswith("render/pass/") for k in refs) or
                        relative in (manifest.get("entry"),manifest.get("wasmSource")) or
                        relative in manifest.get("scriptParts",[])):
                    result[key] = sha(path.read_bytes())
                continue
            if resource in {"view/observer","view/modal","travel/presentation","economy/offer","actor/outfit"} or resource.startswith(("camera/layer/","outfit/layer/","pose/layer/","outfit/slot/")) or any(
                    path.relative_to(base).as_posix()==t.get("preview") for t in manifest.get("trials",[])):
                # Actual command schemas and hot-switch policy are checked by the host.
                continue
            if resource.startswith("story/nodes/"):
                node = json.loads(path.read_bytes())
                for step in node["steps"]:
                    if step["op"]=="dialogue": step.pop("text",None)
                    if step["op"]=="wait": step.pop("seconds",None)
                result[key] = node
            elif path.suffix == ".ts":
                text = path.read_text("utf-8")
                # Numeric expressions inside existing bodies may hot swap;
                # signature, type, declaration and state-shape changes do not.
                declarations = re.findall(r"(?:interface\s+\w+\s*\{[^}]*\}|(?:function\s+\w+|(?:const|let|var)\s+\w+\s*=\s*)\s*\([^)]*\)\s*:\s*[\w\[\]]+)", text, re.S)
                # Only named i32-compatible route handlers are exempt. The TS
                # compiler, plan and VM still validate the concrete ABI/site.
                def handler(decl):
                    sig = re.fullmatch(r"function\s+(\w+)\s*\(\s*\w+\s*:\s*number\s*\)\s*:\s*number",decl)
                    return sig and sig[1] in native
                declarations = [d for d in declarations if not handler(d)]
                depth = 0; globals_ = []
                for line in text.splitlines():
                    clean = line.split("//", 1)[0].strip()
                    if depth == 0 and re.match(r"^(?:let|var|const)\s+", clean): globals_.append(clean)
                    depth += clean.count("{") - clean.count("}")
                result[key] = {"declarations": declarations, "globals": globals_}
            elif path.suffix == ".c" and path.relative_to(base).as_posix() == manifest.get("wasmSource"):
                result[key] = sha(c_without_routes(path.read_text("utf-8"),native).encode("utf-8"))
            else:
                result[key] = sha(path.read_bytes())
    return result


def run(command):
    try:
        result = subprocess.run([str(x) for x in command], capture_output=True, text=True,
                                encoding="utf-8", timeout=120)
        text = result.stdout if result.returncode == 0 else result.stderr or result.stdout
        response = json.loads(text)
        if result.returncode or not response.get("ok"):
            raise ProjectError("build.failed", "Build or plan failed", cause=response.get("error", response))
        return response["data"]
    except ProjectError:
        raise
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        raise ProjectError("tool.failed", str(error)) from error


class Project:
    def __init__(self, session: Path, workspace: Path, host: Path, clang: Path, key: Path, sdk=None):
        self.sdk = sdk
        self.session = Path(session).resolve()
        self.workspace = Path(workspace).resolve()
        self.host = Path(host).resolve()
        self.clang = Path(clang).resolve()
        self.key = Path(key).resolve()
        self.drafts = {}
        self._draft_bases = {}
        self._candidate_hashes = {}
        self._cache_hashes = {}
        if self.session == self.workspace or self.session.is_relative_to(self.workspace):
            raise ProjectError("path.invalid", "Session must be outside workspace")
        self.session.mkdir(parents=True, exist_ok=True)
        self.packages = PACKAGES
        self.lab_pin = None
        self.custom_profile = None
        self.baseline = None
        config = self.workspace / "profile.json"
        if config.exists():
            if config.is_symlink() or config.stat().st_size > 65536:
                raise ProjectError("profile.invalid", "Expected local profile.json")
            self.custom_profile = json.loads(config.read_bytes())
            if not isinstance(self.custom_profile,dict) or not isinstance(self.custom_profile.get("enabled"),list):
                raise ProjectError("profile.invalid", "Expected base and enabled")
            names = [self.custom_profile.get("base"), *self.custom_profile["enabled"]]
            if len(names)>256 or not all(isinstance(k,str) and re.fullmatch(r"[a-z][a-z0-9_.-]{0,95}",k)
                                       and not k.endswith(".") and ".." not in k for k in names) or len(set(names))!=len(names):
                raise ProjectError("profile.invalid", "Expected distinct portable package IDs")
            self.packages = tuple(sorted(names))
        if not self.workspace.exists():
            self.workspace.mkdir(parents=True)
            for name in self.packages:
                shutil.copytree(TEMPLATES / name, self.workspace / name)
        if not self.workspace.is_dir():
            raise ProjectError("path.invalid", "Workspace must be a directory")

    def files(self):
        if self.custom_profile is not None and json.loads((self.workspace / "profile.json").read_bytes())!=self.custom_profile:
            raise ProjectError("profile.changed", "Reopen the author session for the new selection")
        paths = []
        for name in self.packages:
            root = self.workspace / name
            if not root.is_dir() or root.is_symlink() or root.resolve().parent!=self.workspace:
                raise ProjectError("path.invalid", "Missing package directory", path=name)
            for path in root.rglob("*"):
                if path.is_symlink() or (hasattr(path, "is_junction") and path.is_junction()):
                    raise ProjectError("path.invalid", "Links are not project inputs", path=str(path))
                if path.is_file():
                    paths.append(path.relative_to(self.workspace).as_posix())
        return sorted(paths)

    def _path(self, relative):
        if not isinstance(relative, str) or relative not in self.files():
            raise ProjectError("path.invalid", "Path is not an existing project file", path=relative)
        return self.workspace / relative

    def read(self, path, raw=False):
        try:
            source = self._path(path)
            # raw is for byte-exact rollback. Keep normalized editor reads.
            return source.read_bytes().decode("utf-8") if raw else source.read_text(encoding="utf-8")
        except UnicodeError as error:
            raise ProjectError("file.not_text", "File is not UTF-8", path=path) from error

    def revision(self):
        digest = hashlib.sha256()
        for name in self.files():
            data = (self.workspace / name).read_bytes()
            encoded = name.encode("utf-8")
            digest.update(len(encoded).to_bytes(4, "big") + encoded + len(data).to_bytes(8, "big") + data)
        return digest.hexdigest()

    def draft(self, path, text):
        base = self.read(path)
        if not isinstance(text, str):
            raise ProjectError("draft.invalid", "Draft must be text", path=path)
        if path not in self.drafts:
            self._draft_bases[path] = base
        self.drafts[path] = text

    def discard(self, path):
        self.drafts.pop(path, None)
        self._draft_bases.pop(path, None)

    def _guard(self, expected, edits, save_draft=False):
        actual = self.revision()
        if expected != actual:
            conflicts = {}
            for path in self.drafts:
                disk = self.read(path)
                if self._draft_bases[path] != disk:
                    conflicts[path] = "".join(difflib.unified_diff(self._draft_bases[path].splitlines(True),
                        disk.splitlines(True), fromfile="draft base", tofile="external disk"))
            raise ProjectError("revision.stale", "Workspace changed externally", expected=expected,
                               actual=actual, diffs=conflicts)
        for path, text in edits.items():
            current = self.read(path)
            if not isinstance(text, str):
                raise ProjectError("edit.invalid", "Edit must be text", path=path)
            if save_draft and (path not in self.drafts or self.drafts[path] != text):
                raise ProjectError("draft.conflict", "Only the exact saved draft may be committed", path=path)
            if path in self.drafts and (not save_draft or self.drafts[path] != text or self._draft_bases[path] != current):
                diff = "".join(difflib.unified_diff(self.drafts[path].splitlines(True), text.splitlines(True),
                                                   fromfile="editor draft", tofile="proposed edit"))
                if self._draft_bases[path] != current:
                    diff = "".join(difflib.unified_diff(self._draft_bases[path].splitlines(True), current.splitlines(True),
                                                       fromfile="draft base", tofile="external disk")) + diff
                raise ProjectError("draft.conflict", "Unsaved editor draft conflicts with edit", path=path, diff=diff)
            if path in self.drafts and self.drafts[path] == text:
                continue
            # Reading current before writes ensures text decoding and path checks complete.
            _ = current

    def check(self, expected: str, edits: dict, save_draft=False):
        if not isinstance(edits, dict):
            raise ProjectError("edit.invalid", "Edits must be an object")
        self._guard(expected, edits, save_draft)
        for name, text in edits.items():
            self._path(name).write_text(text, encoding="utf-8", newline="")
            self.drafts.pop(name, None)
            self._draft_bases.pop(name, None)
        revision = self.revision()
        builds = self.session / "builds"; builds.mkdir(exist_ok=True)
        candidate = builds / ("candidate-" + uuid.uuid4().hex)
        candidate.mkdir()
        library = candidate / "library"; library.mkdir()
        snapshots = candidate / "sources"; snapshots.mkdir()
        cache = self.session / "cache"; cache.mkdir(exist_ok=True)
        trust = {}; reused = []; contracts = {}
        try:
            # Cache is keyed by package bytes, compiler sources, tools and signing identity.
            tools = [TOOLS / "build.py", TOOLS / "compile.cjs", *TOOLS.glob("capability_sdk.cjs"), *TOOLS.glob("capability_hints.py"), TOOLS / "wasm.py", TOOLS / "sign.cjs", self.host, self.clang, self.key]
            tool_hash = sha(b"".join(bytes.fromhex(sha(p.read_bytes())) for p in tools))
            for name in self.packages:
                shutil.copytree(self.workspace / name, snapshots / name)
            if tree_hash(snapshots) != revision or self.revision() != revision:
                raise ProjectError("revision.stale", "Workspace changed while taking snapshot")
            for name in self.packages:
                source = snapshots / name
                package_hash = hashlib.sha256(tool_hash.encode())
                for path in sorted(p for p in source.rglob("*") if p.is_file()):
                    package_hash.update(path.relative_to(source).as_posix().encode() + b"\0" + bytes.fromhex(sha(path.read_bytes())))
                cached = cache / package_hash.hexdigest()
                cache_key = package_hash.hexdigest()
                if cached.exists() and (cache_key not in self._cache_hashes or tree_hash(cached) != self._cache_hashes[cache_key]):
                    cached = cache / (cache_key + "-" + uuid.uuid4().hex)
                if not cached.exists():
                    temp = cache / ("stage-" + uuid.uuid4().hex); temp.mkdir()
                    try:
                        try:
                            report = run([sys.executable, "-B", TOOLS / "build.py", source, temp / "package.p4mod",
                                          "--host", self.host, "--key", self.key, "--clang", self.clang,
                                          "--sdk", temp / "sdk"])
                        except ProjectError as exc:
                            exc.diagnostic.update(stage="package", package=name, revision=revision,
                                                  manifest=name + "/mod.json")
                            raise
                        (temp / "report.json").write_text(json.dumps(report), encoding="utf-8")
                        temp.rename(cached)
                        self._cache_hashes[cached.name] = tree_hash(cached)
                    finally:
                        if temp.exists(): shutil.rmtree(temp)
                else:
                    reused.append(name)
                report = json.loads((cached / "report.json").read_text("utf-8"))
                trust[name] = report["publicKey"]
                contracts[name] = report.get("contracts", {})
                shutil.copyfile(cached / "package.p4mod", library / (name + ".p4mod"))
                shutil.copytree(cached / "sdk", candidate / "sdk" / name)
            (candidate / "trust.json").write_text(json.dumps(trust), encoding="utf-8")
            profile = self.custom_profile or {"base": "pal4.base", "enabled": ["demo.power", "demo.cap"],
                       "hookOrder": {TARGET: {"after": ["demo.power/boost", "demo.cap/limit"]}}}
            if self.lab_pin is not None:
                from crosscheck import bind_base
                bind_base(self.lab_pin,library,profile,trust)
                (candidate / "trust.json").write_text(json.dumps(trust), encoding="utf-8")
            (candidate / "profile.json").write_text(json.dumps(profile), encoding="utf-8")
            try:
                plan = run([self.host, "plan", library, candidate / "trust.json", candidate / "profile.json"])
            except ProjectError as exc:
                exc.diagnostic.update(stage="plan", revision=revision)
                raise
            if self.sdk:
                self.sdk.export_plan(plan,candidate / "sdk" / "engine")
            if revision != self.revision():
                raise ProjectError("revision.stale", "Workspace changed during build", expected=revision, actual=self.revision())
            changed = structure(snapshots, self.packages)
            if self.baseline is None:
                self.baseline = changed if self.custom_profile else structure(TEMPLATES)
            baseline = self.baseline
            restart = sorted(key for key in set(baseline) | set(changed) if baseline.get(key) != changed.get(key))
            report = {"contracts":contracts, "digest": plan["lockSha256"], "root": str(candidate), "revision": revision,
                      "plan": plan, "reused": reused, "sdk": str(candidate / "sdk"),
                      "sources": str(snapshots), "restart": restart, "requiresRestart": restart,
                      "hotReload": [] if restart else list(self.packages)}
            (candidate / "candidate.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
            report["candidateSha256"] = tree_hash(candidate)
            self._candidate_hashes[str(candidate)] = report["candidateSha256"]
            return report
        except ProjectError:
            raise
        except (OSError, ValueError, KeyError, TypeError) as error:
            raise ProjectError("project.failed", str(error)) from error

    def verify(self, candidate: dict):
        try:
            root = Path(candidate["root"]).resolve(strict=True)
            expected = self._candidate_hashes.get(str(root))
            if (root.parent != (self.session / "builds").resolve() or not expected or
                    candidate.get("candidateSha256") != expected or tree_hash(root) != expected):
                raise ValueError("candidate missing, untrusted or modified")
            saved = json.loads((root / "candidate.json").read_text("utf-8"))
            if saved["digest"] != candidate["digest"] or saved["revision"] != candidate["revision"]:
                raise ValueError("candidate identity mismatch")
            return {"ok": True, "digest": saved["digest"], "candidateSha256": expected}
        except (OSError, ValueError, KeyError, TypeError) as error:
            raise ProjectError("candidate.invalid", str(error)) from error

    def restore(self, expected: str, candidate: dict):
        self._guard(expected, {})
        if self.drafts:
            path = sorted(self.drafts)[0]
            diff = "".join(difflib.unified_diff(self.read(path).splitlines(True), self.drafts[path].splitlines(True),
                                               fromfile="disk", tofile="editor draft"))
            raise ProjectError("draft.conflict", "Unsaved editor draft blocks restore", path=path, diff=diff)
        try:
            self.verify(candidate)
            root = Path(candidate["root"]).resolve(strict=True)
            if root.parent != (self.session / "builds").resolve() or not root.name.startswith("candidate-"):
                raise ValueError("candidate outside session")
            saved = json.loads((root / "candidate.json").read_text("utf-8"))
            if saved["digest"] != candidate["digest"] or saved["revision"] != candidate["revision"]:
                raise ValueError("candidate identity mismatch")
            source = root / "sources"
            # Verify snapshots before touching workspace; compare names and hashes.
            files = {p.relative_to(source).as_posix(): p.read_bytes() for name in self.packages
                     for p in (source / name).rglob("*") if p.is_file() and not p.is_symlink()}
            current = set(self.files())
            if set(files) != current:
                raise ValueError("snapshot file set differs; manual resolution required")
            check = hashlib.sha256()
            for name, data in sorted(files.items()):
                encoded = name.encode("utf-8")
                check.update(len(encoded).to_bytes(4, "big") + encoded + len(data).to_bytes(8, "big") + data)
            if check.hexdigest() != saved["revision"]:
                raise ValueError("snapshot revision mismatch")
            for name, data in files.items():
                (self.workspace / name).write_bytes(data)
            if self.revision() != saved["revision"]:
                raise ValueError("snapshot revision mismatch")
            return {"revision": saved["revision"], "digest": saved["digest"]}
        except (OSError, ValueError, KeyError, TypeError) as error:
            raise ProjectError("restore.failed", str(error)) from error
