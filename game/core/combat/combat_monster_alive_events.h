#pragma once
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_system_manager_events.h"
#include <functional>

namespace pal4::portable {
class CombatPropertyChainOwner;
// The actor factory shares the original +92 notification path for both teams.
class CombatMonsterAliveEvents final : public ICombatMonsterStateServices {
public:
    using PropertyLookup=std::function<CombatPropertyChainOwner&(std::uint32_t)>;
    CombatMonsterAliveEvents(CombatActorRegistry&,pal4::NativeScriptEventRouter&,
                             CombatSystemManagerEvents&,ICombatSchedulingContext&,
                             PropertyLookup properties={});
    ~CombatMonsterAliveEvents();
    void BecomePlayerAlive(std::uint32_t actor);
    ICombatSystemState& CanonicalState() override;
    void MirrorLevel(CombatMonsterModel&,std::int32_t) override;
    void BecomeAlive(CombatMonsterModel&,std::uint32_t actor) override;
private:
    void NotifyAlive(std::uint32_t actor);
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
