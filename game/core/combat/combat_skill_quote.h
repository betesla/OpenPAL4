#pragma once
#include <cstdint>
#include <functional>
#include <optional>

namespace pal4::portable {
// For the active command only. No payment, target acquisition or actor ownership.
struct CombatSkillQuote {
    std::int32_t cost;
    bool allowed;
};
using CombatSkillPreview=std::function<std::optional<CombatSkillQuote>(std::uint32_t actor,std::uint32_t skill)>;

// Synchronously consumed inside CreateNext only. No value: original path;
// empty callable: use the native failed-repeat fallback. A live callable
// commits the very quote checked by the repeat transition, not a second price.
using CombatRepeatCast=std::function<std::uint32_t(std::uint32_t target)>;
using CombatRepeatOffer=std::function<std::optional<CombatRepeatCast>(std::uint32_t actor,std::uint32_t skill)>;
}
