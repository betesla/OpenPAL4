"""Check dependencies which must stay independent of the selected game host."""
from pathlib import Path
import re
import sys

GAME = Path(__file__).resolve().parents[1]
INCLUDE = re.compile(rb'^\s*#\s*include\s*[<"]([^">]+)[">]', re.MULTILINE)
MODULES = ("app", "core", "diagnostics", "media", "ports", "render", "ui", "tests")
# Paths relative to game/ are also valid include names.
RULES = {
    "core": {"app", "ports", "render", "ui/rmlui", "ui/cegui", "SDL.h", "SDL2", "vulkan",
             "quickjs.h", "wasm3.h", "m3_env.h"},
    "media": {"app"},
}


def omitted_in_public_tree(source, target):
    """The public source archive excludes the proprietary RW reference host."""
    if not (GAME.parent / "SOURCE_MANIFEST.json").is_file():
        return False
    if source.is_relative_to(GAME / "tests"):
        if target == GAME.parent / "tools/portable/librw_host_probe/native_host_fixture.h":
            return True
        if target.is_relative_to(GAME / "ui/cegui"):
            return True
        return any(target.is_relative_to(GAME / "ports/windows_rw" / area)
                   for area in ("ui", "renderware", "application", "angelscript",
                                "package", "d3dx9", "audio_miles"))
    return (source, target) in {
        (GAME / "app/combat/staged_services.cpp", GAME / "ui/cegui/cegui_system_initializer.h"),
        (GAME / "ui/game/ui_frame_manager_cegui.h", GAME / "ui/cegui/cegui_renderer_profile.h"),
    }


def main():
    violations = []
    for module in MODULES:
        forbidden = RULES.get(module, set())
        for source in (GAME / module).rglob("*"):
            if source.suffix not in {".h", ".hpp", ".cpp", ".inc"}:
                continue
            for raw in INCLUDE.findall(source.read_bytes()):
                name = raw.decode("utf-8").replace("\\", "/")
                if name.startswith("."):
                    candidate = (source.parent / name).resolve()
                    if not candidate.is_file() and not omitted_in_public_tree(source, candidate):
                        violations.append(f"{source.relative_to(GAME)} cannot resolve {name}")
                        continue
                    if not candidate.is_relative_to(GAME):
                        continue
                    name = candidate.relative_to(GAME).as_posix()
                elif (name.partition("/")[0] in MODULES and not (GAME / name).is_file()
                      and not omitted_in_public_tree(source, (GAME / name).resolve())):
                    violations.append(f"{source.relative_to(GAME)} cannot resolve {name}")
                if any(name == prefix or name.startswith(prefix + "/") for prefix in forbidden):
                    violations.append(f"{source.relative_to(GAME)} includes {raw.decode()}")
    if violations:
        print("\n".join(sorted(violations)), file=sys.stderr)
        return 1
    print("Game host dependency checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
