"""Assemble and verify an offline, versioned author SDK; never publishes."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import stat
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[3]
MODS = ROOT / "tools/mods"
VERSION = "0.5.0-p11-dev"
TOOLS = ("build.py", "compile.cjs", "capability_sdk.cjs", "capability_hints.py", "sign.cjs", "wasm.py", "compiler.md", "guest.md", "resolution.md")
PROJECTS = {
    "combat": ("pal4.base", "demo.power", "demo.cap", "demo.award", "demo.death"),
    "examples": ("demo.art", "demo.a", "demo.b", "demo.c", "demo.d", "points"),
    "story": ("demo.trial", "demo.wardrobe", "demo.blade", "demo.market", "demo.direction"),
    "services": ("demo.link", "demo.tactics", "demo.presentation", "demo.formation"),
    "actors": ("demo.costume",), "network": ("example",),
    "render": ("demo.detail", "demo.wet", "demo.lighting", "demo.grade", "demo.dusk", "demo.rune", "demo.sun"),
    "world": ("lantern.isle", "lantern.log"),
}
DOCS = ("library/CONTRACTS.md", "story/ROOT_RULES.md", "story/ECONOMY.md", "services/README.md", "actors/README.md",
        "render/README.md", "render/sun.md", "examples/points/README.md",
        "examples/points/verify.py", "examples/points/verify_receivers.py", "world/README.md", "network/README.md",
        "ports/p10/README.md", "ports/p10/gameplay.d.ts", "ports/p10/database/README.md",
        "ports/p10/battle/README.md", "ports/p10/content/README.md", "ports/p10/world/README.md",
        "ports/p10/battle/decide.ts", "ports/p10/battle/decide.c")
SDK_FILES = ("README.md", "selftest.py", "matrix.py", "sdk_runtime.py")
PREVIEW = "preview/tools/mods/"
EDITOR = ("acceptance.py", "bridge_test.py", "crosscheck.py", "crosscheck.md",
          "engine_sdk.py", "engine_sdk.md", "evidence.py", "headless.py", "impact.py",
          "iteration.py", "player.py", "project.py", "protocol.py", "README.md", "repair.md", "session.py",
          "studio.py", "verify.py", "visual.py", "visual.md", "visual_acceptance.py",
          "visual_android.py", "visual_session.py", "test_crosscheck.py")
RUNNERS = ("combat/live.py", "combat/verify.py", "combat/m01-field.txt",
           "ports/p10/replay.py", "ports/android_game/replay.py", "ports/android_game/README.md",
           "ports/android_game/ReplaySetup.java", "ports/android_game/build-instrument.ps1",
           "library/tests/compare_battle.py", "ports/P7.md",
           "render/paired_frames.py", "render/lighting_evidence.py", "render/receiver_replay.py",
           "render/paired_frames.md", "examples/points/verify_receivers.py")
ROUTES = ("opening_inputs.txt", "m01_cave_memory_near_waypoints.txt")
ROUTE_DIR = "game/tests/routes/vk_story_fixtures/"


def preview_members(files):
    """Keep the same relative import/route tree as development, including both verify.py files.

    Nothing is discovered by walking a user's worktree. The only project data
    entering this mirror are the already allowlisted, source-only combat kits.
    """
    result = {PREVIEW+name: "tools/"+name for name in TOOLS}
    for name in files:
        if name.startswith("samples/combat/"):
            result[PREVIEW+name.removeprefix("samples/")] = name
    for name in (*RUNNERS, *("dev/"+item for item in EDITOR)):
        result[PREVIEW+name] = None
    for name in ROUTES:
        result["preview/"+ROUTE_DIR+name] = None
    return result


def preview(files):
    for name,source in preview_members(files).items():
        if source:
            files[name] = files[source]
            continue
        path = ROOT / name.removeprefix("preview/")
        if (not path.resolve(strict=True).is_relative_to(ROOT) or path.is_symlink()
                or not path.is_file() or path.stat().st_size > 2*1024*1024):
            raise ValueError("unsafe editor source: "+name)
        files[name] = path.read_bytes()


def safe(path):
    return (not PurePosixPath(path).is_absolute() and ":" not in path and "\\" not in path and
            all(part not in ("", ".", "..") for part in path.split("/")))


def members(project):
    return {"mod.json", *project.get("resources", {}).values(), *project.get("scriptParts", []),
            *(project[k] for k in ("entry", "wasmSource", "wasm") if k in project)}


def projects(files):
    # Do not sweep an author's directory for private keys, dumps or caches.
    index = {}
    for group, names in PROJECTS.items():
        for name in names:
            directory = MODS / group / name
            manifest = json.loads((directory / "mod.json").read_bytes())
            package = manifest["id"]
            if package in index: raise ValueError("duplicate SDK package: " + package)
            index[package] = group + "/" + name
            for path in sorted(members(manifest)):
                member = directory / path
                if (not safe(path) or not member.resolve(strict=True).is_relative_to(directory.resolve())
                        or member.is_symlink() or member.stat().st_size > 32 * 1024 * 1024):
                    raise ValueError("invalid project member: " + path)
                files["samples/" + index[package] + "/" + path] = member.read_bytes()
    files["samples/index.json"] = json.dumps(index, sort_keys=True, indent=2).encode()
    return index


def sha(data): return hashlib.sha256(data).hexdigest()


def compiler(files, directory):
    required = ("package.json", "LICENSE.txt", "lib/typescript.js", "lib/lib.es2020.d.ts")
    paths = {directory / path for path in required}
    paths.update((directory / "lib").glob("lib.*.d.ts"))
    for extra in ("ThirdPartyNoticeText.txt", "SECURITY.md", "README.md", "lib/typescript.d.ts"):
        if (directory / extra).is_file(): paths.add(directory / extra)
    for path in sorted(paths):
        if path.is_symlink() or not path.resolve(strict=True).is_relative_to(directory):
            raise ValueError("external TypeScript dependency")
        if not path.is_file() or path.stat().st_size > 32 * 1024 * 1024: raise ValueError("invalid TypeScript file")
        files["vendor/node_modules/typescript/" + path.relative_to(directory).as_posix()] = path.read_bytes()


def assemble(output, typescript):
    output = Path(output).resolve(); typescript = Path(typescript).resolve(strict=True)
    if output.exists(): raise ValueError("output already exists")
    package = json.loads((typescript / "package.json").read_text(encoding="utf-8"))
    if package.get("name") != "typescript" or package.get("version") != "5.9.3":
        raise ValueError("expected TypeScript 5.9.3 package directory")
    files = {"tools/" + name: (MODS / name).read_bytes() for name in TOOLS}
    for name in (*SDK_FILES, "test_capabilities.py"): files[name] = Path(__file__).with_name(name).read_bytes()
    for name in ("manager.py", "verify.cjs"):
        files["manager/" + name] = (MODS / "manager" / name).read_bytes()
    samples = projects(files)
    preview(files)
    for name in DOCS: files["samples/" + name] = (MODS / name).read_bytes()
    for schema in ("database_schema.inc", "database_schema_v2.inc"):
        files["reference/" + schema] = (ROOT / "game/core/mods" / schema).read_bytes()
    for name in ("VK-MOD目录核对快照.json", "VK-MOD作品覆盖与验收矩阵.md"):
        files["reference/" + name] = (ROOT / "docs/architecture" / name).read_bytes()
    compiler(files, typescript)
    files["README.txt"] = ("OpenPAL4 author SDK " + VERSION + "\n"
        "Offline SDK: Node, Python, Clang wasm32 and a matching pal4_mod host are supplied locally.\n"
        "Set NODE_PATH to vendor/node_modules; see tools/compiler.md.\n"
        "PC editor session + MCP stdio: preview/tools/mods/dev/README.md and crosscheck.md.\n"
        "See README.md for offline tests, conflict diagnostics and device boundaries.\n").encode()
    manifest = {"format": 1, "version": VERSION, "typescript": "5.9.3", "editor": PREVIEW+"dev",
                "projects": sorted(samples),
                "files": {name: {"size": len(data), "sha256": sha(data)} for name, data in sorted(files.items())}}
    files["sdk-manifest.json"] = json.dumps(manifest, sort_keys=True, separators=(",", ":")).encode()
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("xb") as raw:
        with zipfile.ZipFile(raw, "w", compression=zipfile.ZIP_STORED) as archive:
            for name, data in sorted(files.items()):
                info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0)); info.create_system = 3
                info.external_attr = (stat.S_IFREG | 0o644) << 16
                archive.writestr(info, data)
    return {"version": VERSION, "sha256": sha(output.read_bytes()), "files": len(files)}


def verify(path):
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        if len(names) != len(set(names)) or "sdk-manifest.json" not in names: raise ValueError("invalid member set")
        for entry in archive.infolist():
            if (not safe(entry.filename) or stat.S_ISLNK(entry.external_attr >> 16)
                    or entry.file_size > 32 * 1024 * 1024): raise ValueError("unsafe SDK member")
        manifest = json.loads(archive.read("sdk-manifest.json"))
        if "editor" in manifest:
            declared = preview_members(names)
            if (manifest["editor"] != PREVIEW+"dev" or
                    set(declared) != {name for name in names if name.startswith("preview/")}):
                raise ValueError("incomplete or unexpected editor source")
            for name,source in declared.items():
                if source and archive.read(name) != archive.read(source):
                    raise ValueError("editor compiler/template mismatch: "+name)
        elif any(name.startswith("preview/") for name in names):
            raise ValueError("missing editor declaration")
        if manifest.get("format") != 1 or manifest.get("version") != VERSION: raise ValueError("unsupported SDK version")
        if set(names) != set(manifest["files"]) | {"sdk-manifest.json"}: raise ValueError("manifest member mismatch")
        if not set(SDK_FILES).issubset(names) or "samples/index.json" not in names:
            raise ValueError("missing author SDK entry points")
        index = json.loads(archive.read("samples/index.json"))
        expected = {group + "/" + name for group, members in PROJECTS.items() for name in members}
        if set(index.values()) != expected or sorted(index) != manifest.get("projects"):
            raise ValueError("incomplete SDK project inventory")
        for package, directory in index.items():
            prefix = "samples/" + directory + "/"
            project = json.loads(archive.read(prefix+"mod.json"))
            if project["id"] != package: raise ValueError("project ID mismatch")
            if any(prefix + item not in names for item in members(project)): raise ValueError("missing project member")
        for name, entry in manifest["files"].items():
            data = archive.read(name)
            if len(data) != entry["size"] or sha(data) != entry["sha256"]: raise ValueError("SDK checksum mismatch: " + name)
    return {"version": manifest["version"], "sha256": sha(Path(path).read_bytes()), "files": len(names)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    build = sub.add_parser("assemble"); build.add_argument("output", type=Path); build.add_argument("--typescript", type=Path, required=True)
    check = sub.add_parser("verify"); check.add_argument("archive", type=Path)
    args = parser.parse_args()
    try:
        result = assemble(args.output, args.typescript) if args.command == "assemble" else verify(args.archive)
        print(json.dumps({"ok": True, "data": result}))
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        print(json.dumps({"ok": False, "error": str(error)}), file=sys.stderr); return 1
    return 0


if __name__ == "__main__": sys.exit(main())
