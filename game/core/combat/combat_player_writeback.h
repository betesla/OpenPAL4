#pragma once

#include <span>

namespace pal4::portable {
class CombatRoster;
class PlayerRoster;
class CombatSkillSystemOwner;
struct OriginalCombatData;
struct EquipmentInstance;

// Writes each Player directly in the shared native order. Unsupported live
// Scene skill operations fail at their invocation after earlier writes.
void SyncCombatPlayers(const CombatRoster&, PlayerRoster&,
                       std::span<const EquipmentInstance>,
                       const OriginalCombatData* data=nullptr,
                       CombatSkillSystemOwner* skills=nullptr);
}
