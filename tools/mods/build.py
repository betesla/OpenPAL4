"""Build once, sign, then ask the real native reader to verify before publication."""
import argparse
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

import wasm

HERE = Path(__file__).resolve().parent
MAX_ARCHIVE_BYTES = 64 << 20
MAX_MEMBERS = 8192  # Includes mod.json and each small stream descriptor.


def encode(value):
    return json.dumps(value, ensure_ascii=False, sort_keys=True, allow_nan=False,
                      separators=(",", ":")).encode()


def unique(pairs):
    obj = dict(pairs)
    if len(obj) != len(pairs):
        raise ValueError("Duplicate JSON member")
    return obj


def member_name(relative):
    # Match game/core/mods/paths.h even for fragments, whose separate names
    # never reach the archive reader. Reject OS aliases before touching disk.
    if (not isinstance(relative, str) or not re.fullmatch("[a-zA-Z0-9_./-]{1,240}", relative)
            or any(not name or len(name) > 100 or name.startswith(".") or name.endswith(".") or
                   re.fullmatch(r"con|prn|aux|nul|(?:com|lpt)[0-9]", name.split(".")[0].lower())
                   for name in relative.split("/"))):
        raise ValueError(f"Invalid member name: {relative}")


def source(root, relative):
    member_name(relative)
    path = root
    for component in relative.split("/"):
        path = path / component
        if path.is_symlink() or path.is_junction():
            raise ValueError("Links are not package inputs")
    if (not path.is_file() or not path.resolve().is_relative_to(root)
            or path.stat().st_size > MAX_ARCHIVE_BYTES):
        raise ValueError(f"Missing, external or oversized file: {relative}")
    return path.read_bytes()


def sign(command, key, data=b""):
    result = subprocess.run(["node", HERE / "sign.cjs", command, key], input=data,
                            timeout=30, capture_output=True)
    if result.returncode:
        raise ValueError("Signing failed. Verify the local Ed25519 key and Node installation")
    return result.stdout


def archive(files, key):
    # Archive budget includes the magic, count, per-entry lengths, names
    # and detached 64-byte signature, not just payloads.
    size = 12 + 64 + sum(8 + len(name.encode("ascii")) + len(data) for name, data in files.items())
    if not files or len(files) > MAX_MEMBERS or size > MAX_ARCHIVE_BYTES:
        raise ValueError("Package exceeds format limits")
    body = bytearray(b"P4MOD1\r\n" + struct.pack("<I", len(files)))
    for name, data in sorted(files.items()):
        member = name.encode("ascii")
        body += struct.pack("<II", len(member), len(data)) + member + data
    return body + sign("sign", key, body)


def line_breaks(text):
    # TypeScript recognises CRLF as one break and U+2028 / U+2029 as breaks.
    return (text.count("\n") + text.count("\r") - text.count("\r\n")
            + text.count("\u2028") + text.count("\u2029"))


def remap_diagnostics(error, origins):
    """Report author coordinates without changing the canonical signed map."""
    if not origins or error.get("code") != "TS_DIAGNOSTIC":
        return error
    for item in error.get("details", []):
        line = item.get("line")
        if item.get("source") != origins[0][0] or not isinstance(line, int) or line < 1:
            continue
        # Compiler errors at an inserted separator / EOF belong to the end
        # of the preceding source. Never parse untrusted // Source: comments.
        for path, start, end in reversed(origins):
            if line >= start:
                if path != origins[0][0] or line > end:
                    item.update(mergedSource=item["source"], mergedLine=line,
                                source=path, line=min(line, end) - start + 1)
                break
    return error


def source_project(project, manifest, files, temp, origins=None):
    """Link explicit TS fragments without adding a runtime module loader.

    Keep the entry first and the same name. This preserves existing function
    keys, and the signed, merged input is also the exact source in the map.
    """
    if "scriptParts" not in manifest:
        return project
    parts = manifest["scriptParts"]
    entry = manifest.get("entry")
    if (not isinstance(entry, str) or not entry.startswith("src/") or not entry.endswith(".ts")
            or entry not in files or not isinstance(parts, list) or not 1 <= len(parts) <= 128):
        raise ValueError("scriptParts requires a TypeScript entry and 1..128 sources")
    member_name(entry)
    seen = {entry.casefold()}
    physical = set()

    def distinct(path):
        stat = (project / path).stat()
        if stat.st_ino:
            identity = stat.st_dev, stat.st_ino
            if identity in physical:
                raise ValueError(f"Duplicate TypeScript input file: {path}")
            physical.add(identity)

    distinct(entry)
    merged = bytearray(files[entry])
    try:
        first = merged.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise ValueError(f"Invalid UTF-8 TypeScript entry: {entry}") from exc
    locations = [(entry, 1, 1 + line_breaks(first))]
    # The separator's initial LF completes a trailing CR instead of creating
    # a second line. Keep all original line endings and the entry BOM intact.
    start = locations[0][2] + 3 - first.endswith("\r")
    for path in parts:
        if (not isinstance(path, str) or not path.startswith("src/") or
                not path.endswith(".ts") or path.casefold() in seen):
            raise ValueError(f"Invalid or duplicate TypeScript part: {path}")
        seen.add(path.casefold())
        raw = source(project, path)
        distinct(path)
        try:
            text = raw.decode("utf-8-sig")
        except UnicodeDecodeError as exc:
            raise ValueError(f"Invalid UTF-8 TypeScript part: {path}") from exc
        header = f"\n;\n// Source: {path}\n".encode()
        body = text.encode()
        if len(merged) + len(header) + len(body) + 1 > MAX_ARCHIVE_BYTES:
            raise ValueError("Combined source exceeds package limit")
        merged.extend(header)
        merged.extend(body)
        merged.extend(b"\n")
        end = start + line_breaks(text)
        locations.append((path, start, end))
        start = end + 4 - text.endswith("\r")
    root = temp / "source"
    target = root / entry
    target.parent.mkdir(parents=True)
    files[entry] = bytes(merged)
    target.write_bytes(files[entry])
    del manifest["scriptParts"]
    (root / "mod.json").write_bytes(encode(manifest))
    if origins is not None:
        origins.extend(locations)
    return root


class Diagnostic(Exception):
    pass


def build(args, temp):
    project = args.project.resolve(strict=True)
    manifest = json.loads(source(project, "mod.json"), object_pairs_hook=unique)
    if any(k in manifest for k in ("digest", "functions")):
        raise ValueError("digest and functions are generated, not author inputs")
    files = {}
    # Source text is portable; binary game resources are never transcoded.
    for key in ("entry", "wasmSource"):
        if key in manifest:
            path = manifest[key]
            if not isinstance(path, str) or not path.startswith("src/"):
                raise ValueError("Empty or invalid source path")
            files[path] = source(project, path)
    for path in sorted(set(manifest.get("resources", {}).values())):
        if not path.startswith(("content/", "shaders/")):
            raise ValueError("Resources must use content/ or shaders/")
        files[path] = source(project, path)
    trials = manifest.get("trials", [])
    if not isinstance(trials, list):
        raise ValueError("trials must be an array")
    for entry in trials:
        if not isinstance(entry, dict):
            raise ValueError("trial must be an object")
        for key, suffix in (("save", ".dat"), ("preview", ".png")):
            if key not in entry and key == "preview":
                continue
            path = entry.get(key)
            if not isinstance(path, str) or not path.startswith("content/") or not path.endswith(suffix):
                raise ValueError("invalid trial " + key + " path")
            files[path] = source(project, path)
    from capability_hints import infer, declare
    hints = infer(manifest, files)
    if getattr(args, "declare", False):
        declare(manifest, hints)
    stage = temp / "build"
    origins = []
    inputs = source_project(project, manifest, files, temp, origins)
    # Keep legacy direct builds compatible with pre-capability hosts.
    extended = manifest.get("events") or "scene.director" in manifest.get("provides", {}) or any(
        str(name).startswith("vk.") for group in ("requires", "optional")
        for name in manifest.get(group, {}).get("capabilities", []))
    compiler_flags = []
    if extended or args.sdk:
        compiler_flags = ["--host" if extended else "--reference-host", args.host]
    result = subprocess.run(["node", HERE / "compile.cjs", inputs, stage, *compiler_flags],
                            capture_output=True, timeout=60)
    if result.returncode:
        raise Diagnostic(remap_diagnostics(json.loads(result.stderr), origins))
    functions = json.loads((stage / "functions.json").read_bytes())
    if "entry" in manifest:
        for name in ("dist/main.js", "dist/main.js.map"):
            files[name] = (stage / name).read_bytes()
    if "wasmSource" in manifest:
        name = manifest["wasmSource"]
        if not name.endswith(".c") or "wasm" in manifest or not args.clang:
            raise ValueError("wasmSource requires src/*.c, --clang and no precompiled wasm")
        manifest["wasm"] = "dist/module.wasm"
        files["dist/module.wasm"] = wasm.build(args.clang, files[name], manifest["id"], name, stage, functions)
    elif "wasm" in manifest:
        name = manifest["wasm"]
        if not name.startswith("src/") or not name.endswith(".wasm"):
            raise ValueError("Expected src/*.wasm")
        files[name] = source(project, name)
    for name in ("sdk/pal4.d.ts", "sdk/pal4.h"):
        files[name] = (stage / name).read_bytes()
    manifest["functions"] = functions
    files["mod.json"] = encode(manifest)
    public = sign("public", args.key).decode().strip()
    (temp / "trust.json").write_bytes(encode({manifest["id"]: public}))
    candidate = temp / "candidate.bin"
    candidate.write_bytes(archive(files, args.key))
    check = subprocess.run([args.host, "inspect", candidate, temp / "trust.json"],
                           capture_output=True, timeout=30)
    response = json.loads(check.stdout)
    if check.returncode or not response["ok"]:
        raise Diagnostic(response["error"])
    if args.sdk:
        args.sdk.mkdir(parents=True, exist_ok=True)
        for name in ("pal4.d.ts", "pal4.h"):
            data = files["sdk/" + name]
            if not extended:
                if name == "pal4.h":
                    data = data.removesuffix(b"#endif\n") + (stage / "reference.h").read_bytes() + b"#endif\n"
                else:
                    data = (stage / "reference.d.ts").read_bytes() + data
            (args.sdk / name).write_bytes(data)
        (args.sdk / "capabilities.json").write_bytes((stage / "sdk/capabilities.json").read_bytes())
        (args.sdk / "functions.json").write_bytes(encode(functions))
    candidate.replace(args.output)
    return dict(id=manifest["id"], publicKey=public, digest=response["data"]["digest"],
                functions=functions, contracts=hints)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--key", type=Path, required=True)
    parser.add_argument("--sdk", type=Path)
    parser.add_argument("--declare", action="store_true", help="Pin inferred contracts before signing without editing author sources")
    parser.add_argument("--clang", type=Path)
    args = parser.parse_args()
    try:
        if args.output.suffix != ".p4mod":
            raise ValueError("Output must be a .p4mod file")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=args.output.parent) as root:
            report = build(args, Path(root))
        print(json.dumps(dict(ok=True, data=report)))
    except Exception as error:
        detail = error.args[0] if isinstance(error, Diagnostic) else dict(
            code="build.invalid", package="", field="project", message=str(error), details={})
        print(json.dumps(dict(ok=False, error=detail)), file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
