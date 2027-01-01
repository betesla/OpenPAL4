#pragma once
#include "core/combat/magic_window_skill_catalog.h"
#include <cstdint>
#include <span>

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
    // Remove selected schools from a single active player's private profile.
    [[nodiscard]] bool Refund(std::uint32_t player,unsigned schools);
    // Validate debits with the same live Magic table the user is viewing.
    [[nodiscard]] bool RefundInvestments(std::uint32_t player,unsigned schools,
                                         std::span<const MagicDbSkillRecord> catalog);
private:
    PlayerRoster& players_;
};
}
