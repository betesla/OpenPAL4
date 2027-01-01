"""Create ephemeral signed APK test assets. No real game content or signing key is packaged."""
import hashlib
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from build import archive, encode, sign


def generate(output: Path):
    output.mkdir(parents=True, exist_ok=True)

    def write(name, data):
        with (output / name).open("xb") as handle:
            handle.write(data)

    full = bytes(range(256)) * 256
    tail = b"stream-tail-Android-35"
    parts = [hashlib.sha256(data).hexdigest() for data in (full, tail)]
    for digest, data in zip(parts, (full, tail)):
        write(digest + ".p4chunk", data)
    write("corrupt.p4chunk", b"!" * len(tail))
    descriptor = dict(schema=1, chunkSize=len(full), size=len(full)*2 + len(tail),
                      chunks=[parts[0], parts[0], parts[1]])
    with tempfile.TemporaryDirectory(prefix="stream-test-key-") as temp:
        private = Path(temp) / "sign.pem"
        public = sign("keygen", private).decode().strip()
        for name, prefix, payload in [
            ("fixture.stream", "stream/", encode(descriptor)),
            ("fixture.alias", "vfs/", b"conflicting local file"),
            ("fixture.invalid", "stream/", encode(dict(descriptor, chunkSize=123))),
        ]:
            manifest = dict(format=1, id=name, role="extension", hostApi="^1.0.0", version="1.0.0",
                            resources={prefix+"scene/test.bin": "content/test.bin"})
            write(name+".p4mod", archive({"mod.json": encode(manifest), "content/test.bin": payload}, private))
        write("stream-proof.json", encode(dict(key=public, hashes=parts, bytes=len(full)+len(tail))))


if __name__ == "__main__":
    generate(Path(sys.argv[1]))
