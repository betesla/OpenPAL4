"""Check the unsigned entry HAP, not merely the Hvigor exit code."""
import hashlib
import json
from pathlib import Path
import struct
import sys
import zipfile


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check(path):
    with zipfile.ZipFile(path) as z:
        require(z.testzip() is None, "bad ZIP CRC")
        names = set(z.namelist())
        require(len(names) == len(z.infolist()), "duplicate ZIP entries")
        # A signing block would sit between the final local record and central directory.
        last = max(z.infolist(), key=lambda entry: entry.header_offset)
        with path.open("rb") as f:
            f.seek(last.header_offset + 26)
            name_size, extra_size = struct.unpack("<HH", f.read(4))
            end = f.tell() + name_size + extra_size + last.compress_size
            f.seek(end)
            if last.flag_bits & 8:
                end += 16 if f.read(4) == b"PK\x07\x08" else 12
            require(end == z.start_dir, "unexpected block before ZIP central directory")
        require(not any(p.upper().endswith((".RSA", ".DSA", ".EC", ".P7B", ".P12")) for p in names),
                "unexpected signature or signing material")
        require("module.json" in names and z.getinfo("ets/modules.abc").file_size > 0, "missing app or ArkTS")
        libs = ["libmain.so", "libpal4input.so", "libsteam_codec.so", "libc++_shared.so",
                "libSDL3.so", "libSDL2-2.0.so.0", "libSDL2_mixer-2.0.so.0"]
        for name in libs:
            data = z.read("libs/arm64-v8a/" + name)
            require(data[:6] == b"\x7fELF\x02\x01" and struct.unpack_from("<HH", data, 16) == (3, 183),
                    f"not an AArch64 ELF shared library: {name}")
            if name == "libmain.so":
                require(b"SDL_main\x00" in data, "missing SDL_main")
            if name == "libSDL3.so":
                require(b"provideArkTSObjects" in data, "missing OHOS SDL bridge")
        raw = "resources/rawfile/steam/"
        pin = json.loads(z.read(raw + "hd-ui.json"))
        require(hashlib.sha256(z.read(raw + "ui.tsv")).hexdigest() == pin["indexSha256"], "bad UI index")
        require(len(z.read(raw + "cpks.txt").splitlines()) == 85, "bad CPK index")
        require(not any(p.lower().endswith((".cpk", ".pal4data", "/ui.zip")) for p in names),
                "game data or UI archive was packaged")
        print(f"Verified unsigned ARM64 HAP: {path.name}, {path.stat().st_size} bytes, {len(libs)} libraries")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
