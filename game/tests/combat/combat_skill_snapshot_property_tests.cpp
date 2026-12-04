#include "core/combat/combat_skill_snapshot_property.h"

#include <array>
#include <bit>
#include <iostream>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;

int main() {
    try {
        std::array<std::uint8_t, 336u> primary{};
        std::array<std::uint32_t, 84u> conditions{};
        for (std::size_t i = 0; i < conditions.size(); ++i)
            conditions[i] = 0xa5000000u + static_cast<std::uint32_t>(i);
        const auto tail82 = conditions[82];
        const auto tail83 = conditions[83];

        SetCombatSkillSnapshotGroup4(primary, conditions, 0, 12.5f);

        if (conditions[61] != std::bit_cast<std::uint32_t>(12.5f) ||
            conditions[82] != tail82 || conditions[83] != tail83)
            throw std::runtime_error("GameManager snapshot mapping exceeded its 82 condition words");
        std::cout << "Combat Skill snapshot 82/84 boundary passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
