"""Read-only snapshot on the dedicated emulator. No launch, push, install or writes on Android."""

import argparse
import hashlib
import json
import re
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
TREE = HERE.parents[3]
PKG = "org.pal4.port.vkmods.library"
BASE = "pal4.base"


def check(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def read(path):
    return json.loads(Path(path).read_bytes())


def save(path, obj):
    Path(path).write_text(json.dumps(obj, indent=2, ensure_ascii=False), encoding="utf8")


def digest(f):
    with Path(f).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def fresh(out):
    out = out.resolve()
    check(not out.is_relative_to(TREE), "use a new private directory outside the tree")
    out.mkdir(parents=True, exist_ok=False)
    return out


def arguments(description, *, android=False, dual=False):
    p = argparse.ArgumentParser(description=description)
    for name in ["old", "seal", "out"]:
        p.add_argument("--" + name, type=Path, required=True)
    if dual:
        p.add_argument("--new", type=Path, required=True)
    if android:
        for name in ("adb", "serial", "avd"):
            p.add_argument("--" + name, required=True)
    return p


def sealed_apk(a):
    actual = a.seal / "android/base.apk"
    seal = read(a.seal / "seal.json")
    check(
        seal["abi"] == "x86_64" and digest(actual) == seal["files"]["android/base.apk"]["sha256"],
        "wrong lab APK",
    )
    return actual


def expected(path):
    row = read(path / "profile.lock")["packages"][BASE]
    check(
        re.fullmatch(r"\d+\.\d+\.\d+", row["version"])
        and row["digest"] == digest(path / "library/pal4.base.p4mod"),
        "official digest/version mismatch",
    )
    return row


def versions(a):
    old, new = expected(a.old), expected(a.new)

    def number(row):
        return tuple(map(int, row["version"].split(".")))

    check(number(new) > number(old), "not an upgrade")
    check(read(a.old / "trust.json")[BASE] == read(a.new / "trust.json")[BASE], "different official signer")
    return old, new


class Lab:
    def run(self, *args, raw=False, optional=False):
        proc = subprocess.run([self.adb, "-s", self.serial, *args], capture_output=True, timeout=150)
        if optional and proc.returncode and b"No such file or directory" in proc.stderr + proc.stdout:
            return None
        check(proc.returncode == 0, "ADB: " + proc.stderr.decode(errors="replace")[:400])
        return proc.stdout if raw else proc.stdout.decode("utf8").strip()

    def private(self, *args, **kwargs):
        return self.run("shell", "-T", "run-as", PKG, *args, **kwargs)

    def __init__(self, args):
        apk = digest(sealed_apk(args))
        self.adb, self.serial = args.adb, args.serial
        check(re.fullmatch(r"emulator-\d+", self.serial), "emulator only")
        avd = self.run("emu", "avd", "name").splitlines()[0].strip()
        check(avd == args.avd, "not the isolated emulator")
        marker = json.loads(
            self.run("shell", "-T", "cat", f"/sdcard/Android/data/{PKG}/files/pal4-replay-marker.json")
        )
        check(
            marker.get("schema") == 1 and marker.get("package") == PKG and marker.get("avd") == avd,
            "invalid lab marker",
        )
        path = self.run("shell", "pm", "path", PKG).removeprefix("package:")
        check(re.fullmatch(r"/data/app/[A-Za-z0-9_./=~-]+/base\.apk", path), "not a single private apk")
        actual = self.run("shell", "sha256sum", path).split()[0]
        self.identity = dict(apk=actual, serial=self.serial, avd=avd, package=PKG, marker=marker)
        check(actual == apk, "wrong installed APK SHA256 " + actual)

    def snapshot(self):
        def db():
            return self.private("cat", "files/mods/repository.json", raw=True)

        raw = db()
        repo = json.loads(raw)
        base = repo["installed"][BASE]
        sha = base["sha256"]
        check(re.fullmatch("[0-9a-f]{64}", sha), "bad private library name")
        archive = self.private("sha256sum", "files/mods/library/" + sha + ".p4mod").split()[0]
        check(archive == sha, "installed archive damaged")
        evidence = {}
        for file in ("live/profile.json", "live/lock.json", "live/profile.lock"):
            data = self.private("cat", "files/mods/" + file, raw=True, optional=True)
            evidence[file] = hashlib.sha256(data).hexdigest() if data is not None else None
        saves = {}
        for root in ("files/mods/play/save", "files/save"):
            names = self.private("ls", "-1", root, optional=True)
            if names is None:
                continue
            for name in names.splitlines():
                if not re.fullmatch(r"[A-Za-z0-9_.-]+\.(?:dat|png|bmp|jpg)", name, re.I):
                    continue
                f = root + "/" + name
                saves[f] = self.private("sha256sum", f).split()[0]
        check(raw == db(), "repository changed during read; repeat while idle")
        return dict(
            identity=self.identity,
            repoHash=hashlib.sha256(raw).hexdigest(),
            generation=repo["generation"],
            base=base,
            signer=repo["authors"][BASE],
            profile=repo["profile"],
            lock=repo["lock"],
            live=evidence,
            saves=saves,
            others={k: r["sha256"] for k, r in repo["installed"].items() if k != BASE},
            rollback=base.get("previous"),
        )


def attest(state, official):
    check(
        state["base"]["version"] == official["version"] and state["base"]["sha256"] == official["digest"],
        "wrong installed base version/digest",
    )
    check(
        state["profile"]["base"] == BASE and state["lock"]["packages"][BASE] == official,
        "not using the expected official base",
    )


if __name__ == "__main__":
    a = arguments(__doc__, android=True).parse_args()
    lab = Lab(a)
    state = lab.snapshot()
    attest(state, expected(a.old))
    check(state["signer"] == read(a.old / "trust.json")[BASE], "wrong pinned signer")
    save(fresh(a.out) / "old.json", state)
    print("Verified baseline", state["base"]["version"], "saves", len(state["saves"]))
