"""Reject dependencies from the shared runtime back to catalog entries.

A name check is a regression guard, not a substitute for reviewing whether an
interface encodes a single work's mechanics. Official content, signing tools,
test fixtures and the author projects themselves are not runtime code.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re

LIBRARY = Path(__file__).resolve().parents[1]
TREE = LIBRARY.parents[2]
ROOTS = (
    "game/core/mods", "game/core/extensions", "game/app/mods", "game/render/vulkan/mods",
    "launcher/ports/android/java/org/pal4/port", "launcher/ports/android/jni",
)
FILES = (
    "game/app/sdl/main.cpp", "game/app/combat/staged_services.cpp", "game/app/combat/live_battle.cpp",
    "game/ui/rmlui/rmlui_combat_staged_services.cpp",
    "game/ports/android/app/src/vulkan/java/org/pal4/port/VulkanActivity.java",
)
EXTENSIONS = {".cpp", ".h", ".inc", ".hpp", ".c", ".java", ".kt", ".glsl"}


def catalog():
    ids = set(json.loads((LIBRARY / "sources.json").read_bytes())["entries"])
    for name in ("sources", "extra_sources"):
        entries = json.loads((LIBRARY / "gameplays" / (name + ".json")).read_bytes())["entries"]
        ids.update(row["id"] for row in entries)
    if not ids or "pal4.base" in ids:
        raise ValueError("expected a third-party catalog")
    return ids


def policy(ids):
    suffixes = "|".join(re.escape(item) for item in sorted(ids, key=len, reverse=True))
    return re.compile(r"(?<![a-z0-9_.])(?:" + suffixes + r")(?![a-z0-9_.])", re.I)


def main(overlay=None, surface=None):
    files = set(map(Path, FILES))
    pinned = {}
    if surface:
        sources = json.loads((surface / "inputs.json").read_bytes())
        for name, digest in sources.items():
            part = Path(name)
            if part.drive or part.root or ".." in part.parts:
                raise ValueError("unexpected path in build input list")
            if part.parts[0] in ("core","ui","render","app","ports","media") and part.suffix in EXTENSIONS:
                pinned[Path("game") / part] = digest
        if not pinned:
            raise ValueError("empty player surface")
        files.update(pinned)
    for parent in ROOTS:
        for tree in (TREE, overlay):
            if tree is None:
                continue
            files.update(p.relative_to(tree) for p in (tree / parent).rglob("*")
                         if p.suffix in EXTENSIONS and p.is_file())
    ids = catalog()
    pattern = policy(ids)
    violations = []
    for path in sorted(files):
        file = overlay / path if overlay and (overlay / path).is_file() else TREE / path
        raw = file.read_bytes()
        if path in pinned and sha256(raw).hexdigest() != pinned[path]:
            raise ValueError("stale input in player surface: " + str(path))
        text = raw.decode("utf8")
        for found in pattern.finditer(text):
            line = 1 + text.count("\n", 0, found.start())
            violations.append(f"{path}:{line}: {found.group()}")
    if violations:
        raise SystemExit("Runtime mentions third-party package IDs:\n" + "\n".join(violations))
    print(f"No catalog ID literals: {len(files)} source files, {len(ids)} works")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--overlay", type=Path, help="optional changed sources, same tree layout")
    mode.add_argument("--surface", type=Path, help="also check the exact pinned player inputs except tests")
    args = parser.parse_args()
    if args.overlay and not args.overlay.is_dir():
        parser.error("missing overlay directory")
    main(args.overlay, args.surface)
