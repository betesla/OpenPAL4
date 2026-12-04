#pragma once
#include "core/combat/combat_command_selection.h"
namespace pal4::portable {
class CombatActorRegistry;class CombatStageEntry;
// Original alternate stage iterator: the first member of the opposing stage.
class CombatStageAttackSelection final : public ICombatAttackSelection {
public:
    CombatStageAttackSelection(CombatActorRegistry&,CombatStageEntry&);
    std::uint32_t AttackMode(std::uint32_t actor) override;
    std::optional<std::uint32_t> FirstOpposingActor(std::uint32_t actor) override;
private:CombatActorRegistry& actors_;CombatStageEntry& stage_;
};
}
