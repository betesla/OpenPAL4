#pragma once
#include <cstdint>
namespace pal4::portable {
class PlayerRoster;
// 575D0E: read the live Scene Player script facet's virtual +20 value.
[[nodiscard]] std::uint32_t CombatPlayerSourcePriority(const PlayerRoster&,std::uint32_t index);
}
