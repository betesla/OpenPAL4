"""Re-resolve every PC catalog profile with the sealed native Android CLI.

No game launches, trust edits, profile writes in the app or media transfers.
This verifies signatures, block declarations and plan parity, not gameplay.
"""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import uuid
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from assemble import BASE, ROOT, check, read, save, sha

PACKAGE = "org.pal4.port.vkmods.library"


def valid(name):
    check(re.fullmatch(r"[a-z][a-z0-9_.-]{0,95}", name) and ".." not in name, "invalid package name")
    return name


def prepare(args):
    seal = read(args.seal / "seal.json")
    check(seal["abi"] == "x86_64", "expect x86_64 lab")
    for name in ("android/base.apk", "android/pal4_mod", "windows/pal4_mod.exe"):
        check(sha(args.seal / name) == seal["files"][name]["sha256"], "unsealed " + name)
    index = read(args.dist / "index.json")
    entries = index["entries"]
    receipt = read(args.profiles / "receipt.json")
    check(receipt["catalog"] == sha(args.dist / "index.json"), "wrong catalog")
    check(receipt["host"] == index["host"] == seal["files"]["windows/pal4_mod.exe"]["sha256"],
          "plans from another PC CLI")
    check(receipt["entries"] == len(entries), "incomplete matrix")
    names = ["off", *sorted(entries)]
    names.extend(key for key in ("team", "playback", "pacing", "drops", "mixed")
                 if (args.profiles / key / "profile.lock").is_file())
    check(len(names) == len(set(names)), "ambiguous profile names")
    check(not args.out.resolve().is_relative_to(ROOT), "use a private directory")
    root = args.out / "staging"
    args.out.mkdir(parents=True, exist_ok=False)
    vault = root / "packages"
    vault.mkdir(parents=True)
    # Only local inputs verified by the fixed desktop host. Never use a binary
    # from the port catalog, the device or an archive search path.
    shutil.copyfile(args.seal / "android/pal4_mod", root / "pal4_mod")
    with zipfile.ZipFile(args.seal / "android/base.apk") as apk:
        (root / "libc++_shared.so").write_bytes(apk.read("lib/x86_64/libc++_shared.so"))
    source = args.profiles / "off/library" / (BASE + ".p4mod")
    shutil.copyfile(source, vault / source.name)
    for name, record in entries.items():
        file = args.dist / "packages" / (valid(name) + ".p4mod")
        dest = vault / file.name
        shutil.copyfile(file, dest)
        check(sha(dest) == record["digest"], "unexpected archive: " + name)
    # All shell path fragments use numeric indexes or validated package IDs.
    script = ["set -eu", "chmod 700 pal4_mod", 'export LD_LIBRARY_PATH="$PWD"']
    for i, name in enumerate(names):
        source = args.profiles / name
        folder = root / str(i)
        (folder / "library").mkdir(parents=True)
        for file in ("profile.json", "trust.json"):
            shutil.copyfile(source / file, folder / file)
        # adb push does not transfer empty directories. Make the mount points
        # on the device. Android shell policy may disallow hard links even on
        # its own volume. Use independent read-only inputs for every plan.
        script.append(f"mkdir -p {i}/library")
        copies = []
        for package in read(folder / "trust.json"):
            archive = valid(package) + ".p4mod"
            check((vault / archive).is_file(), "missing " + package)
            script.append(f"cp packages/{archive} {i}/library/{archive}")
            copies.append(f"{i}/library/{archive}")
        script.append(f"./pal4_mod plan {i}/library {i}/trust.json {i}/profile.json")
        # Retain the vault for the next plan, not one copy per dependency
        # per profile. A failed plan leaves its exact inputs for inspection.
        if copies:
            script.append("rm " + " ".join(copies))
    (root / "plan.sh").write_text("\n".join(script) + "\n", encoding="ascii", newline="\n")
    return root, names


def main(a):
    check(re.fullmatch("emulator-[0-9]+", a.serial), "emulator only")

    def adb(*commands, timeout=60, script=None):
        return subprocess.run([a.adb, "-s", a.serial, *commands], check=True,
                              stdout=subprocess.PIPE, input=script, timeout=timeout).stdout

    check(adb("emu", "avd", "name").splitlines()[0].decode() == a.avd, "wrong AVD")
    marker = json.loads(adb("exec-out", "cat", "/sdcard/Android/data/" + PACKAGE +
                            "/files/pal4-replay-marker.json"))
    check(marker["avd"] == a.avd and marker["schema"] == 1 and marker["package"] == PACKAGE,
          "not a marked private deployment")
    stage, names = prepare(a)
    remote = "/data/local/tmp/pal4-plan-" + uuid.uuid4().hex
    adb("shell", "mkdir", remote)
    save(a.out / "run.json", dict(remote=remote, deployment=marker["deployment"], profiles=names,
                                  seal=sha(a.seal / "seal.json")))
    adb("push", str(stage) + "/.", remote, timeout=360)
    for filename in ("pal4_mod", "libc++_shared.so", "plan.sh"):
        check(adb("shell", "sha256sum", remote + "/" + filename).split()[0].decode() ==
              sha(stage / filename), "transfer mismatch: " + filename)
    raw = adb("exec-out", "sh", "-c", "cd " + remote + " && sh plan.sh", timeout=900)
    (a.out / "results.jsonl").write_bytes(raw)
    verify_results(a, names, raw)
    # Only unlink files staged by this run in the fresh UUID directory.
    # Never recursively remove an unrecognised file or touch app storage.
    cleanup = ["set -eu", "cd " + remote]
    for i in range(len(names)):
        cleanup.extend([f"rm {i}/profile.json {i}/trust.json", f"rmdir {i}/library {i}"])
    for archive in sorted((stage / "packages").glob("*.p4mod")):
        cleanup.append("rm packages/" + valid(archive.stem) + ".p4mod")
    cleanup.extend(["rmdir packages", "rm pal4_mod libc++_shared.so plan.sh", "cd ..",
                    "rmdir " + remote])
    adb("shell", "-T", "sh", "-s", script=("\n".join(cleanup) + "\n").encode("ascii"))


def verify_results(a, names, raw):
    records = raw.splitlines()
    check(len(records) == len(names), "incomplete native Android plans; inspect results.jsonl")
    locks = {}
    for name, line in zip(names, records):
        result = json.loads(line)
        check(result.get("ok"), "Android resolver rejected " + name)
        plan = result["data"]
        root = a.profiles / name
        lock = root / "profile.lock"
        check(plan["lock"] == read(lock) and plan["lockSha256"] == sha(lock), "different graph: " + name)
        blocks = root / "blocks.json"
        check(plan["streams"] == (read(blocks) if blocks.is_file() else {}), "different blocks: " + name)
        locks[name] = plan["lockSha256"]
    save(a.out / "receipt.json", dict(locks=locks, platform="android-x86_64", gameplayVerified=False))
    print("Native Android signature and lock parity:", len(names), "profiles")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("seal", "profiles", "dist", "out", "adb"):
        parser.add_argument("--" + option, type=Path, required=True)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--avd", required=True)
    main(parser.parse_args())
