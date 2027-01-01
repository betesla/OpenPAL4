"""Shared offline author harness. All inputs come from the unpacked SDK and explicit local tools."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys


def require(value, message):
    if not value:
        raise RuntimeError(str(message))


def write(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")


def load(path):
    return json.loads(path.read_bytes())


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def profile(*enabled, base="pal4.base", **options):
    return dict(base=base, enabled=list(enabled), **options)


class Lab:
    def __init__(self, sdk, host, key, output):
        self.sdk = sdk.resolve(strict=True)
        self.host = host.resolve(strict=True)
        self.key = key.resolve(strict=True)
        self.output = output.resolve()
        self.output.mkdir(parents=True, exist_ok=False)
        self.sources = {ident: self.sdk / "samples" / directory
                        for ident, directory in load(self.sdk / "samples/index.json").items()}
        self.env = dict(os.environ, NODE_PATH=str(self.sdk / "vendor/node_modules"))
        self.public = subprocess.run(["node", self.sdk / "tools/sign.cjs", "public", self.key], check=True,
                                     capture_output=True, timeout=30).stdout.decode("ascii").strip()
        sys.path.insert(0, str(self.sdk / "manager"))
        from manager import Manager, ManagerError
        self.manager = Manager(self.output / "manager", self.host)
        self.manager_error = ManagerError

    def build(self, name, clang=None, source=None, suffix=""):
        source = source or self.sources[name]
        target = self.output / "published" / (name + suffix + ".p4mod")
        command = [sys.executable, "-B", self.sdk / "tools/build.py", source, target, "--host", self.host,
                   "--key", self.key, "--sdk", self.output / "types" / (name + suffix)]
        if clang is not None:
            command += ["--clang", clang]
        child = subprocess.run(command, env=self.env, capture_output=True, timeout=120)
        require(not child.returncode, (name, child.stderr, child.stdout))
        receipt = json.loads(child.stdout)["data"]
        require(receipt["publicKey"] == self.public and receipt["id"] == name, name + ": wrong signer or id")
        return target

    def install(self, files, validate=None):
        entries = [{"id": name, "author": name.partition(".")[0], "path": path} for name, path in files.items()]
        authors = sorted({entry["author"] for entry in entries})
        for author in authors:
            self.manager.trust_author(author, author + ".", self.public)
        self.manager.install_batch(entries, approved_authors=authors, validate_profile=validate)

    def reject(self, selection, code):
        previous = self.manager.status()["planned"]
        try:
            self.manager.preview(selection)
        except self.manager_error as error:
            cause = error.diagnostic.get("cause") or {}
            require(cause.get("code") == code, error.diagnostic)
            require(previous == self.manager.status()["planned"], "failed preview changed active profile")
            return cause
        raise RuntimeError(f"expected {code}, accepted {selection}")

    def run(self, selection, calls=(), publish=False):
        """Read every selected resource through the live runtime; never infer loading from a plan alone."""
        candidate = self.manager.preview(selection)
        if publish:
            self.manager.activate(candidate)
        plan = candidate["plan"]
        root = Path(candidate["root"])
        lock = plan["lock"]
        require(set(lock["order"]) == {selection["base"], *selection["enabled"]}, "unexpected active packages")
        commands = [dict(op="activate", profile=selection, lock=lock, request="offline-sdk")]
        expected = {}
        for key, owner in lock["resources"].items():
            project = self.sources[owner]
            path = load(project / "mod.json")["resources"][key]
            handle = dict(generation=1, key=key, source=owner, path=path)
            commands.extend([dict(op="resource", key=key), dict(op="read", handle=handle)])
            expected[key] = dict(source=owner, sha256=digest(project / path))
        for ident, function, value, _ in calls:
            commands.append(dict(op="call", id=ident, function=function, value=value))
        commands.append(dict(op="stop"))
        request = "".join(json.dumps(item)+"\n" for item in commands)
        child = subprocess.run([self.host, "session", root / "library", root / "trust.json"],
                               input=request.encode(), capture_output=True, timeout=120)
        replies = [json.loads(line) for line in child.stdout.splitlines()]
        require(not child.returncode and len(replies)==len(commands)+1, child.stderr)
        for i, reply in enumerate(replies):
            require(reply.get("ok"), (i, reply))
        data = [reply["data"] for reply in replies]
        require(data[0]["protocol"] == 1 and data[1]["lockSha256"] == plan["lockSha256"] and
                data[1]["active"] and not data[-1]["active"], "runtime lock or lifecycle mismatch")
        offset = 2
        for key, row in expected.items():
            require(data[offset] == commands[offset]["handle"] and data[offset+1]["sha256"] == row["sha256"],
                    "signed content mismatch: " + key)
            offset += 2
        observed = []
        for ident, function, value, wanted in calls:
            actual = data[offset]["result"]
            require(wanted is None or wanted == actual, (ident, function, value, wanted, actual))
            observed.append(dict(package=ident, function=function, input=value, result=actual))
            offset += 1
        return dict(root=str(root), lock=plan["lockSha256"], profile=selection,
                    providers=lock["providers"], resources=expected, calls=observed)
