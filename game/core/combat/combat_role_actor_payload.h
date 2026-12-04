#pragma once
#include "core/combat/combat_actor_registry.h"
#include <stdexcept>
namespace pal4::portable {
// Both live Player and Monster BecomeAlive emit the registry actor identity.
inline std::uint32_t DecodeCombatRoleAliveActor(const CombatActorRegistry& registry,std::uint32_t payload){
    if(!registry.Contains(payload))throw std::invalid_argument("foreign Combat Role alive actor");
    return payload;
}
}
