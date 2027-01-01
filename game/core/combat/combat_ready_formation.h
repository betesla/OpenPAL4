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
    if(!staged_state || stage.empty() || stage.size()>roster.FormationLimit() || stage.size()>roster.Players().size())
        throw std::logic_error("Combat ready gate has an invalid Player formation");
    std::array<bool,9> owners{}; // four DAT identities, five optional guests
    std::array<bool,6> positions{};
    for(const auto& player:roster.Players()) {
        if(!registry.Contains(player.actor) || registry.Kind(player.actor)!=CombatActorKind::player ||
           &registry.Player(player.actor)!=player.model.get() || player.source_index>=owners.size() ||
           bool(player.model->Guest())!=(player.source_index>=4u) || owners[player.source_index])
            throw std::logic_error("Combat ready gate found an unregistered Player");
        owners[player.source_index]=true;
    }
    for(const auto actor:stage){
        if(std::count(stage.begin(),stage.end(),actor)!=1 ||
           std::count_if(roster.Players().begin(),roster.Players().end(),[actor](const auto& player){return player.actor==actor;})!=1)
            throw std::logic_error("Combat ready gate found a duplicate or foreign staged Player");
        const auto entry=std::find_if(roster.Players().begin(),roster.Players().end(),
                                      [actor](const auto& p){return p.actor==actor;});
        if(entry->position>=roster.FormationLimit() || positions[entry->position])
            throw std::logic_error("Combat ready gate found overlapping Player positions");
        positions[entry->position]=true;
    }
    for(const auto actor:stage)staged_state(actor);
}
}
