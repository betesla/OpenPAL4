#pragma once
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_system_manager_events.h"

namespace pal4::portable {
// Supports the original base property chain. Non-base status chains are not
// represented by CombatMonsterModel and must not be attached through this owner.
class CombatMonsterAliveEvents final : public ICombatMonsterStateServices {
public:
    CombatMonsterAliveEvents(CombatActorRegistry&,pal4::NativeScriptEventRouter&,
                             CombatSystemManagerEvents&,ICombatSchedulingContext&);
    ~CombatMonsterAliveEvents();
    ICombatSystemState& CanonicalState() override;
    void MirrorLevel(CombatMonsterModel&,std::int32_t) override;
    void BecomeAlive(CombatMonsterModel&,std::uint32_t actor) override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
