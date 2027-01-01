"""Independent Windows recovery CLI. All commands target an explicit local root."""
import argparse
import json
import subprocess
import sys
import zipfile
from pathlib import Path

from . import EngineStore


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    commands = parser.add_subparsers(dest="action", required=True)
    for name in ("status", "recover", "rollback", "play"):
        commands.add_parser(name)
    trust = commands.add_parser("trust")
    trust.add_argument("publisher", help="owner/repository")
    trust.add_argument("key", help="32-byte Ed25519 public key in lowercase hex")
    trust.add_argument("--accept-native", action="store_true", required=True,
                       help="Native code has full user privileges; private saves are not a sandbox")
    install = commands.add_parser("install")
    install.add_argument("manifest", type=Path)
    install.add_argument("signature", type=Path)
    activate = commands.add_parser("activate")
    activate.add_argument("slot")
    activate.add_argument("lock", type=Path)
    activate.add_argument("--saves", type=Path, help="copy from a directory of numbered DAT/PNG files")
    activate.add_argument("--mod-root", type=Path, help="explicitly copy a signed MOD configuration to private branch")
    activate.add_argument("--timeout", type=int, default=30)
    params = vars(parser.parse_args())
    store = EngineStore(params.pop("root"))
    action = params.pop("action")
    try:
        data = getattr(store, action)(**params)
    except (ValueError, OSError, RuntimeError, subprocess.SubprocessError, zipfile.BadZipFile,
            KeyError, TypeError, EOFError) as exc:
        # Do not leak source paths, save names or command lines into GUI diagnostics.
        code = str(exc) if type(exc) is ValueError else type(exc).__name__
        print(json.dumps({"ok": False, "error": code}))
        return 1
    print(json.dumps({"ok": True, "data": data}))
    return 0


if __name__ == "__main__":
    sys.exit(main())
