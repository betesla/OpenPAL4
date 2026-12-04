#pragma once
#include "core/combat/magic_window_skill_catalog.h"
#include <cstdint>

namespace pal4::portable {
class PlayerRoster;
struct PlayerMagicPoints {
    std::int32_t available{}, remaining{}, invested{};
};
// Data side of the original Magic point click. Casting and UI remain separate.
class PlayerMagicLearning final {
public:
    explicit PlayerMagicLearning(PlayerRoster& players) : players_(players) {}
    [[nodiscard]] std::int32_t Remaining(std::uint32_t player) const;
    [[nodiscard]] PlayerMagicPoints Points(std::uint32_t player, std::uint32_t category) const;
    // Returns true only when this click inserted a mastered skill.
    // An already learned skill requires the unbound cast dialog and throws.
    [[nodiscard]] bool Learn(std::uint32_t player, const MagicDbSkillRecord& record);
private:
    PlayerRoster& players_;
};
}
