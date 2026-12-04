#pragma once
#include "core/combat/combat_roster.h"
#include <algorithm>
#include <functional>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
// Validate the real staged formation separately from the full party roster.
inline void ValidateCombatReadyFormation(const CombatRoster& roster,const std::vector<std::uint32_t>& stage,
                                         const CombatActorRegistry& registry,const std::function<void(std::uint32_t)>& staged_state){
    if(!staged_state || stage.empty() || stage.size()>3u || stage.size()>roster.Players().size())
        throw std::logic_error("Combat ready gate has an invalid Player formation");
    for(const auto& player:roster.Players())
        if(!registry.Contains(player.actor) || registry.Kind(player.actor)!=CombatActorKind::player)
            throw std::logic_error("Combat ready gate found an unregistered Player");
    for(const auto actor:stage){
        if(std::count(stage.begin(),stage.end(),actor)!=1 ||
           std::count_if(roster.Players().begin(),roster.Players().end(),[actor](const auto& player){return player.actor==actor;})!=1)
            throw std::logic_error("Combat ready gate found a duplicate or foreign staged Player");
        staged_state(actor);
    }
}
}
