#pragma once
#include "core/mods/rule.h"
#include <cmath>

namespace pal4::award {
inline constexpr std::string_view api = "pal4.rules.award";

// The two origins never share storage. Expose logical IDs, never table
// addresses, iterator pointers or the live report. No second random draw.
enum class Origin : unsigned { monster, rank };

inline std::uint32_t Count(Origin origin, std::uint32_t item, std::uint32_t roll,
                           int slot, std::uint32_t state, std::uint32_t pool) noexcept {
    double count = 1;
    if (!mods::rules::decide(api,"awardCount",
            {{"origin",static_cast<unsigned>(origin)},{"item",item},{"roll",roll},
             {"slot",slot},{"state",state},{"pool",pool}},
            {{"count",count,0,99,true}}) ||
        !std::isfinite(count) || count < 0 || count > 99 || std::trunc(count) != count)
        return 1u;
    return static_cast<std::uint32_t>(count);
}

inline bool Eligible(std::int32_t slot, std::int32_t level, std::int32_t amount,
                     bool ready, bool inactive, bool focus, bool defeated) noexcept {
    // Max level is a storage/progression invariant, not an unlocked rule.
    if (level >= 99) return false;
    double allowed = defeated ? 0 : 1;
    if (!mods::rules::decide(api,"awardEligibility",
            {{"slot",slot},{"level",level},{"amount",amount},{"ready",ready},
             {"inactive",inactive},{"focus",focus},{"defeated",defeated}},
            {{"allowed",allowed,0,1,true}}) || (allowed != 0 && allowed != 1))
        return !defeated;
    return allowed == 1;
}
}  // namespace pal4::award
