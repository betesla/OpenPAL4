"""Generate a P4Dev release manifest using an existing OpenSSL Ed25519 key."""

import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", type=int, required=True)
    parser.add_argument("--nro", type=Path, required=True)
    parser.add_argument("--private-key", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if not 0 < args.version < 2**64:
        parser.error("version must be a positive 64-bit integer")
    with args.nro.open("rb") as nro:
        nro.seek(16)
        if nro.read(4) != b"NRO0":
            parser.error("input is not an NRO0 file")
        size = nro.seek(0, 2)
        if not 128 <= size <= 512 * 1024 * 1024:
            parser.error("NRO size is outside the P4Dev release limit")
        nro.seek(0)
        sha = hashlib.file_digest(nro, "sha256").hexdigest()
    message = f"PAL4VK1 {args.version} {size} {sha}".encode("ascii")
    with tempfile.TemporaryDirectory() as working:
        unsigned = Path(working) / "release.txt"
        unsigned.write_bytes(message)
        signature = subprocess.check_output([
            "openssl", "pkeyutl", "-sign", "-rawin", "-inkey", str(args.private_key), "-in", str(unsigned)
        ])
    if len(signature) != 64:
        raise ValueError("private key is not an Ed25519 update-signing key")
    with args.output.open("xb") as output:
        output.write(message + b"\n" + signature.hex().encode("ascii") + b"\n")
    print(f"release={args.version} bytes={size} sha256={sha}")


if __name__ == "__main__":
    main()
