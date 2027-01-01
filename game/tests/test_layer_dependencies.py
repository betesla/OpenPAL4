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
                    if not candidate.is_file():
                        violations.append(f"{source.relative_to(GAME)} cannot resolve {name}")
                        continue
                    if not candidate.is_relative_to(GAME):
                        continue
                    name = candidate.relative_to(GAME).as_posix()
                elif name.partition("/")[0] in MODULES and not (GAME / name).is_file():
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
