"""Assemble a private Windows VK manager/launcher and exercise hidden health only."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

from handoff import bind_engine, rollback_engine, local_entry_config
from manager import Manager, ManagerError, atomic, file_digest, read
from engines import EngineStore
from engines.verify_vk import install_vk

HERE = Path(__file__).resolve().parent


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def freeze(root):
    work = root / "build"
    work.mkdir()
    env = dict(os.environ, TEMP=str(work), TMP=str(work), PYINSTALLER_CONFIG_DIR=str(work),
               PYTHONDONTWRITEBYTECODE="1", PYTHONUTF8="1")
    args = [sys.executable, "-B", "-m", "PyInstaller", "--onedir", "--windowed", "--noupx",
            "--name", "VKModManager", "--distpath", root / "dist", "--workpath", work,
            "--specpath", work, "--paths", HERE, "--paths", HERE.parent, "--paths", HERE.parent / "dev",
            "--add-data", str(HERE / "verify.cjs") + ":.", "--hidden-import", "protocol", "--exclude-module", "mcp",
            HERE / "gui.py"]
    with (root / "pyinstaller.log").open("wb") as log:
        subprocess.run(args, cwd=work, env=env, check=True, stdout=log, stderr=subprocess.STDOUT,
                       creationflags=subprocess.CREATE_NO_WINDOW, timeout=600)
    return root / "dist/VKModManager/VKModManager.exe"


def hidden_test(exe, root, host, catalog, keys):
    # Do not include any player files in the test fixture.
    fixture = root / "fixture"
    fixture.mkdir()
    (fixture / "library").mkdir()
    for package in keys:
        name = package + ".p4mod"
        shutil.copyfile(catalog / "packages" / name, fixture / "library" / name)
    atomic(fixture / "trust.json", keys)
    atomic(fixture / "profile.json", {"base": "pal4.base", "enabled": []})
    output = root / "widget-test"
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    subprocess.run([exe, "--self-test", "--host", host, "--fixture", fixture, "--output", output],
                   cwd=exe.parent, check=True, startupinfo=startup, creationflags=subprocess.CREATE_NO_WINDOW,
                   timeout=240)
    report = read(output / "gui-self-test.json", {})
    check(report.get("widgetToggle") == "demo.power" and set(report["widgetRows"]) == set(keys),
          "Frozen GUI verification failed")
    return report["first"]


def assemble(options):
    root, host, vk, catalog, proof, save, data = (getattr(options, key).resolve() for key in
        ("output", "host", "exe", "catalog", "proof", "save", "data"))
    check(os.name == "nt" and not root.exists(), "Use a fresh private Windows directory")
    check(not root.is_relative_to(HERE.parents[2]) and not any(root.is_relative_to(source)
          for source in (host.parent, vk.parent, catalog, proof, save.parent, data)), "Keep output separate")
    check((data / "script.cpk").is_file(), "Expected original gamedata")
    check(save.is_file() and save.suffix.lower() == ".dat" and save.stem.isdecimal(), "Expected one slot DAT")
    check("--managed-play".encode("utf-16-le") in vk.read_bytes(), "Launcher lacks managed-play")
    old_digest = file_digest(save)
    root.mkdir(parents=True)
    frozen = freeze(root)
    # The launcher gets only the VK binary, its dependencies and shaders.
    launcher = root / "launcher"
    launcher.mkdir()
    for path in vk.parent.iterdir():
        if path == vk or path.suffix.lower() in (".dll", ".spv"):
            check(path.is_file() and not path.is_symlink(), "Invalid runtime file")
            shutil.copyfile(path, launcher / path.name)
    tools = root / "host"
    tools.mkdir()
    for path in host.parent.iterdir():
        if path == host or path.suffix.lower() == ".dll":
            check(path.is_file() and not path.is_symlink(), "Invalid host file")
            shutil.copyfile(path, tools / path.name)
    host = tools / host.name
    manager = Manager(root / "manager", host)
    keys = read(proof / "trust.json", {})
    state = manager.install_catalog(catalog, keys)
    check(len(state["installed"]) == 13, "Expected complete private 13-package catalog")
    active = manager.root / "generations" / state["planned"]
    baseline = read(active / "lock.json", None)
    check(baseline == read(proof / "classic.lock", {}) and set(baseline["packages"]) == {"pal4.base"},
          "Wrong official plan")
    store = EngineStore(root / "engines")
    config = frozen.with_name("manager-launch.json")
    atomic(config, dict(host=str(host), managerRoot=str(manager.root), engineRoot=str(store.root), data=str(data)))
    local_entry_config(config)
    check(hidden_test(frozen, root, host, catalog, keys) == file_digest(active / "lock.json"),
          "Frozen manager selected another lock")

    signer = Ed25519PrivateKey.generate()
    publisher = "private/WindowsVK"
    store.trust(publisher, signer.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw).hex(), accept_native=True)
    # Build two signed slot manifests for the same executable. This tests real
    # slot transitions, not a claim of an upgrade between distinct code builds.
    first = install_vk(store, signer, publisher, root, launcher / vk.name, baseline, "0.1.0")
    second = install_vk(store, signer, publisher, root, launcher / vk.name, baseline, "0.1.1")
    invalid = root / "proof-bad-signature"
    invalid.write_bytes(bytes(64))
    try:
        store.install(root / "0.1.1/manifest.json", invalid)
    except ValueError as error:
        check(str(error) == "native.signature", "Unrelated native rejection")
    else:
        raise ValueError("Changed native signature accepted")
    seed = root / "test-source"
    seed.mkdir()
    shutil.copyfile(save, seed / save.name)
    original = bind_engine(manager, store, first, saves=seed)
    broken = manager.preview({"base": "pal4.base", "enabled": ["demo.power"]})
    atomic(Path(broken["root"]) / "lock.json", {"base": "invalid"})
    try:
        bind_engine(manager, store, second, candidate=broken)
    except ManagerError as error:
        check(error.diagnostic["code"] == "candidate.changed", "Unrelated plan rejection")
    else:
        raise ValueError("Damaged candidate accepted")
    check(manager.status()["binding"] == original and store.status()["active"]["branch"] == original["branch"],
          "Failed update displaced healthy engine")
    updated = bind_engine(manager, store, second, candidate=manager.preview(
        {"base": "pal4.base", "enabled": ["demo.power"]}))
    restored = rollback_engine(manager, store)
    check(restored == original and store.status()["active"]["branch"] == original["branch"], "Wrong rollback")
    for bound in (original, updated):
        branch = store.branches / bound["branch"]
        check(file_digest(branch / "user/save" / save.name) == old_digest, "Private slot copy changed")
        check((branch / "health").is_file(), "No signed branch health receipt")
    check(file_digest(save) == old_digest, "Input slot changed")
    cmd = root / "Play-Managed.cmd"
    cmd.write_bytes(("@echo off\r\nsetlocal DisableDelayedExpansion\r\n"
                     'set "PAL4_MANAGER_EXE=%~dp0dist\\VKModManager\\VKModManager.exe"\r\n'
                     'pushd "%~dp0launcher" || exit /b 1\r\n'
                     'start "" "' + vk.name + '"\r\npopd\r\n').encode("ascii"))
    report = dict(exe=str(frozen), launcher=str(cmd), vk=file_digest(launcher / vk.name),
                  host=file_digest(host), packages=len(keys), official=original, updated=updated,
                  restored=restored, rejected=["native.signature", "candidate.changed"],
                  widget="PASS", gameplay="not run")
    atomic(root / "result.json", report)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("exe", "host", "catalog", "proof", "save", "data", "output"):
        parser.add_argument("--" + key, type=Path, required=True)
    print(json.dumps(assemble(parser.parse_args())))
