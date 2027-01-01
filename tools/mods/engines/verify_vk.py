"""Offline private VK health/failed candidate/rollback test; never publishes."""
import argparse
import hashlib
import json
import platform
from pathlib import Path
import shutil
import sys
import zipfile

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from engines import EngineStore


def sha(data): return hashlib.sha256(data).hexdigest()


def install_vk(store, signer, publisher, output, exe, lock_json, version):
    caps = lock_json.get('capabilities', [])
    directory = output / version; directory.mkdir()
    payload = directory / "OpenPAL4-VK.zip"
    # Private build directory is explicit. Include the executable, runtime
    # DLLs and shader files; no saves or original assets enter the archive.
    with zipfile.ZipFile(payload, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(exe, "engine.exe")
        for path in sorted(exe.parent.iterdir()):
            if path.is_file() and not path.is_symlink() and path.suffix.lower() in (".dll", ".spv"):
                z.write(path, path.name)
    blob = payload.read_bytes()
    manifest = {"platform":"windows", "versionName":version, "portVersion":version,
                "coreVersion":"1.0.0", "tag":"windows-v"+version, "file":payload.name,
                "size":len(blob), "sha256":sha(blob), "nativeSource":publisher,
                "nativeArch":platform.machine().lower(), "nativeEntry":"engine.exe",
                "nativeAbi":lock_json["hostApi"], "nativeCapabilities":",".join(caps)}
    raw = json.dumps(manifest, sort_keys=True, separators=(",", ":")).encode()
    (directory / "manifest.json").write_bytes(raw)
    (directory / "signature").write_bytes(signer.sign(raw))
    return store.install(directory / "manifest.json", directory / "signature")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("exe", "mod-root", "lock", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--saves", type=Path)
    args = parser.parse_args()
    exe = args.exe.resolve(strict=True); modroot = args.mod_root.resolve(strict=True)
    lock = args.lock.resolve(strict=True); output = args.output.resolve()
    if output.exists(): parser.error("output must not exist")
    output.mkdir(parents=True)
    signer = Ed25519PrivateKey.generate()
    public = signer.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw).hex()
    store = EngineStore(output / "manager"); publisher = "test/VK"
    store.trust(publisher, public, accept_native=True)
    lock_json = json.loads(lock.read_text(encoding="utf-8"))
    caps = lock_json.get("capabilities", [])
    if not isinstance(caps, list) or not all(isinstance(c, str) for c in caps): raise ValueError("invalid lock capabilities")
    def make(version):
        return install_vk(store, signer, publisher, output, exe, lock_json, version)
    first = make("0.1.0")
    a = store.activate(first, lock, args.saves, mod_root=modroot)
    badroot = output / "bad-mod-root"; shutil.copytree(modroot, badroot)
    (badroot / "profile.json").write_text('{"base":"invalid.missing","enabled":[]}', encoding="utf-8")
    bad = make("0.1.1")
    try:
        store.activate(bad, lock, args.saves, mod_root=badroot)
    except (ValueError, OSError, RuntimeError) as error:
        failure = type(error).__name__ + ": " + str(error)
    else:
        raise RuntimeError("invalid configuration unexpectedly passed health")
    if store.status()["active"] != a: raise RuntimeError("failed candidate displaced healthy version")
    third = make("0.1.2"); c = store.activate(third, lock, args.saves, mod_root=modroot)
    restored = store.rollback()
    if restored != a: raise RuntimeError("rollback did not select first healthy version")
    report = {"first":a,"invalidFailure":failure,"second":c,"rollback":restored,
              "status":store.status(),"note":"Health validates provider and lock, not gameplay or GPU rendering."}
    (output / "verify-vk.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report)); return 0


if __name__ == "__main__": sys.exit(main())
