#pragma once
#include "core/mods/party_effects.h"
#include <functional>
namespace pal4::portable {struct ChapterCombatReport;class CombatStartOwner;}
namespace pal4::mods {
// No VM dependency from the portable combat library. Life is scoped to a
// mounted chapter on the game thread; a prize is never borrowed across ticks.
struct RewardPort {
    using Report=portable::ChapterCombatReport;
    std::function<void(portable::CombatStartOwner&,Report&)> prepare;
    std::function<void(const Report&)> stage;
    std::function<void()> finish;
    std::function<PartyBoost(std::uint32_t)> growth;
};
inline thread_local RewardPort* rewardPort{};
}
