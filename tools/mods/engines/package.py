"""Windows update wire contract + separately trusted native extension."""
import hashlib
import json
import platform
import re
import shutil
import stat
import sys
import zipfile
from pathlib import Path

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey


def require(condition, code):
    if not condition:
        raise ValueError(code)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def bounded(path, limit):
    with Path(path).open("rb") as f:
        data = f.read(limit + 1)
    require(len(data) <= limit, "file.tooLarge")
    return data


def obj(raw):
    def fields(pairs):
        result = dict(pairs)
        require(len(pairs) == len(result), "json.duplicate")
        return result
    result = json.loads(raw.decode("utf-8"), object_pairs_hook=fields)
    require(isinstance(result, dict), "json.object")
    return result


def source(value):
    require(isinstance(value, str) and re.fullmatch(r"[\w.-]+/[\w.-]+", value, re.ASCII)
            and ".." not in value and "." not in value.split("/"), "native.source")
    return value


def version(value):
    return isinstance(value, str) and re.fullmatch(r"(?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){2}", value)


def safe_name(name):
    # No drive/UNC, ADS, short-name aliases, trailing dots or device files.
    for part in name.split("/"):
        require(re.fullmatch(r"[\w.-][\w .-]{0,119}", part, re.ASCII)
                and not part.endswith((".", " "))
                and not re.fullmatch(r"con|prn|aux|nul|com\d|lpt\d", part.split(".")[0].rstrip(), re.I),
                "zip.path")
    return name


def native_capabilities(text):
    """Exact lock names; version is part of the name, never an ABI wildcard."""
    require(isinstance(text, str), "native.capabilities")
    if not text:
        return set()
    result = set()
    for token in text.split(","):
        if "@" in token:
            # Keep the legacy unversioned grammar, but require complete identifiers
            # and a positive canonical decimal major for versioned capabilities.
            valid = re.fullmatch(r"[\w-]+(?:[.:][\w-]+)*@[1-9][0-9]*", token, re.ASCII)
        else:
            valid = re.fullmatch(r"[\w.:-]+", token, re.ASCII)
        require(valid and token not in result, "native.capabilities")
        result.add(token)
    return result


def verify(raw, signature, keys):
    m = obj(raw)
    publisher = source(m.get("nativeSource"))
    require(publisher in keys, "native.untrusted")
    try:
        Ed25519PublicKey.from_public_bytes(bytes.fromhex(keys[publisher])).verify(signature, raw)
    except InvalidSignature as exc:
        raise ValueError("native.signature") from exc
    # Mirror launcher/core/update/update_manifest.cpp Windows channel.
    require(len(raw) <= 4096 and all(type(x) in (str, int, bool) for x in m.values()), "manifest.scalar")
    v = m.get("versionName")
    require(m.get("platform") == "windows" and version(v) and m.get("portVersion", v) == v
            and version(m.get("coreVersion", v)) and m.get("tag") == "windows-v" + v, "manifest.version")
    name = m.get("file")
    require(isinstance(name, str) and len(name) <= 120 and ".." not in name
            and re.fullmatch(r"OpenPAL4-[\w.-]*\.zip", name, re.ASCII), "manifest.file")
    require(type(m.get("size")) is int and 0 < m["size"] <= 512 << 20
            and isinstance(m.get("sha256"), str) and re.fullmatch("[0-9a-fA-F]{64}", m["sha256"]),
            "manifest.payload")
    notes = m.get("releaseNotes", "")
    require(isinstance(notes, str) and len(notes.encode("utf-16-le")) <= 2400
            and not re.search(r"[\x00-\x08\x0b\x0c\x0e-\x1f\x7f-\x9f]", notes), "manifest.notes")
    require(sys.platform == "win32" and m.get("nativeArch") in ("amd64", "arm64")
            and platform.machine().lower() == m["nativeArch"], "native.platform")
    require(version(m.get("nativeAbi")), "native.abi")
    native_capabilities(m.get("nativeCapabilities", ""))
    entry = m.get("nativeEntry")
    require(isinstance(entry, str) and safe_name(entry).lower().endswith(".exe"), "native.entry")
    if "nativeBootstrap" in m:
        require(isinstance(m["nativeBootstrap"], str) and safe_name(m["nativeBootstrap"]), "native.bootstrap")
    return m


def unpack(archive, manifest, dest):
    """Hash and unpack from one handle into a new directory, never overlay DLLs."""
    with archive.open("rb") as f:
        h = hashlib.sha256()
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
        require(f.tell() == manifest["size"] and h.hexdigest() == manifest["sha256"].lower(), "zip.digest")
        with zipfile.ZipFile(f) as z:
            require(len(z.filelist) <= 8192 and sum(i.file_size for i in z.filelist) <= 2 << 30, "zip.limit")
            names = set()
            for info in z.filelist:
                require(info.orig_filename == info.filename and not stat.S_ISLNK(info.external_attr >> 16)
                        and not info.flag_bits & 1, "zip.member")
                name = safe_name(info.filename.removesuffix("/"))
                require(name.lower() not in names, "zip.alias")
                names.add(name.lower())
                out = dest / name
                if info.is_dir():
                    out.mkdir(parents=True, exist_ok=True)
                    continue
                out.parent.mkdir(parents=True, exist_ok=True)
                with z.open(info) as src, out.open("xb") as dst:
                    shutil.copyfileobj(src, dst)
    if "nativeBootstrap" in manifest:
        require((dest / manifest["nativeBootstrap"]).is_file(), "native.bootstrap")
    exe = dest / manifest["nativeEntry"]
    require(exe.is_file(), "native.entry")
    with exe.open("rb") as f:
        require(f.read(2) == b"MZ", "native.pe")
        f.seek(60)
        f.seek(int.from_bytes(f.read(4), "little"))
        machine = {"amd64": b"\x64\x86", "arm64": b"\x64\xaa"}[manifest["nativeArch"]]
        require(f.read(6) == b"PE\0\0" + machine, "native.machine")
    return exe
