#pragma once

#include "core/scripting/script_combat_config.h"

#include <cstdint>

namespace pal4 {

class ScriptCombatVipMonster final {
public:
    // IDA 0x5d89a0, giConfigCombatVipMonster.
    [[nodiscard]] static std::uint32_t Configure(
        std::uint32_t monster_id,
        IScriptCombatConfigRuntime& runtime);
};

}  // namespace pal4
