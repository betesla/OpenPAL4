"""Generate ohos_shaders.h with SPIR-V bytecode embedded as byte arrays."""
import pathlib
import sys

src = pathlib.Path(sys.argv[1])
out = pathlib.Path(sys.argv[2])
mapping = [
    ("kAtomicBasicVertSpv", "atomic_basic.vert.spv"),
    ("kAtomicBasicFragSpv", "atomic_basic.frag.spv"),
    ("kCombatOldTvFragSpv", "combat_oldtv.frag.spv"),
    ("kSceneBlurFragSpv", "scene_blur.frag.spv"),
    ("kSceneInvertFragSpv", "scene_invert.frag.spv"),
]
lines = ["#pragma once", "#include <cstddef>", "#include <cstdint>", "", "namespace pal4::ohos {"]
for sym, name in mapping:
    data = (src / name).read_bytes()
    lines.append("inline constexpr unsigned char %s[%d] = {" % (sym, len(data)))
    for i in range(0, len(data), 16):
        lines.append("    " + ",".join("0x%02x" % b for b in data[i:i + 16]) + ",")
    lines.append("};")
    lines.append("")
lines.append("} // namespace pal4::ohos")
out.write_text("\n".join(lines) + "\n", encoding="utf-8")
