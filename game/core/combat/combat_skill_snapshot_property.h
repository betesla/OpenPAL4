#pragma once

#include "core/session/game_manager_property_access.h"
#include "core/scripting/script_skill_collection.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace pal4::portable {

inline constexpr std::size_t kCombatSkillSnapshotPropertyWords = 84u;
inline constexpr std::size_t kCombatSkillSnapshotConditionWords = 84u;
inline constexpr std::size_t kGameManagerConditionFirstWord =
    1u + kCombatSkillSnapshotPropertyWords;
inline constexpr std::size_t kGameManagerConditionWords =
    std::tuple_size_v<decltype(GameManagerPropertyState::words)> -
    kGameManagerConditionFirstWord;
static_assert(kGameManagerConditionFirstWord == 85u);
static_assert(kGameManagerConditionWords == 82u);
static_assert(kGameManagerConditionWords < kCombatSkillSnapshotConditionWords);

// The actor snapshot has 84 condition words; GameManagerPropertyState has
// room for only the first 82 after its vtable and 84 primary property words.
// The final actor-only words must survive a Group4 update unchanged.
inline void SetCombatSkillSnapshotGroup4(
    const std::array<std::uint8_t, 336u>& primary,
    std::array<std::uint32_t, kCombatSkillSnapshotConditionWords>& conditions,
    std::int32_t index, float value) {
    GameManagerPropertyState image{};
    image.words[0] = ScriptSkillCollection::kVtable;
    std::memcpy(image.words.data() + 1u, primary.data(), primary.size());
    std::copy_n(conditions.begin(), kGameManagerConditionWords,
                image.words.begin() + kGameManagerConditionFirstWord);
    (void)GameManagerPropertyAccess::SetFloatGroup4(image, index, value);
    std::copy_n(image.words.begin() + kGameManagerConditionFirstWord,
                kGameManagerConditionWords, conditions.begin());
}

} // namespace pal4::portable
