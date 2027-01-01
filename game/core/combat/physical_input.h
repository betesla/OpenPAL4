#pragma once

#include "core/combat/combat_normal_damage_calculator.h"

#include <array>
#include <cstdint>

namespace pal4 {

// Unordered bounds and the full draw, not the interpolated multiplier.
struct PhysicalRoll {
    float lower{}, upper{};
    std::uint32_t sample{};
};

struct PhysicalElement {
    std::int32_t stat{}, bonus{};
    float scaling{};
    std::int32_t attacker_element{}, defender_element{};
    PhysicalRoll roll;
    double actor_factor{};
};

// Value snapshot only. No actor addresses, runtime references or RNG access.
struct PhysicalInput {
    std::int32_t attack_stat{};
    float scaling{};
    std::int32_t defense_stat{};
    PhysicalRoll roll;
    double actor_factor{}, target_factor{}, secondary_factor{}, reduction{};
    bool apply_half{};
    double half{1.0};
    std::int32_t bonus{};
    std::array<PhysicalElement, 5> elements{};
};

[[nodiscard]] PhysicalInput CapturePhysicalInput(
    std::uint32_t attacker, std::uint32_t defender, bool skip_half,
    ICombatNormalDamageRuntime& runtime);

}  // namespace pal4
