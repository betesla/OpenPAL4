#pragma once
#include "core/saves/vital_columns.h"
#include "core/session/game_session.h"
#include <bit>
#include <memory>

namespace pal4::portable::chapter_vitals {
inline VitalProjection* active(ChapterHost& h){
    const auto* services=h.game_services.get();
    if(!services || !services->vital_projection || !services->vital_projection->active())return nullptr;
    return services->vital_projection.get();
}
inline void restore(ChapterHost& h,const SaveLayers& layers,PlayerManagerSaveState& players){
    if(!interaction::vitalOwner || layers.layers.empty())return;
    VitalProjection::check(h.game_services!=nullptr);
    auto owner=interaction::vitalOwner();
    if(owner.package.empty() || !std::any_of(layers.layers.begin(),layers.layers.end(),
        [&](const auto& row){return row.package==owner.package;}))return;
    auto state=std::make_shared<VitalProjection>();
    state->owner=std::move(owner);
    try{
        Columns columns(players);
        auto party=columns.read();
        if(state->restore(layers,party)){
            h.game_services->vital_projection=state;
            columns.write(party);
            h.trace<<"vitals projection mounted owner="<<state->owner.package<<std::endl;
        }else h.trace<<"vitals projection dormant owner="<<state->owner.package<<std::endl;
    }catch(const std::exception& e){
        if(state->active())throw;
        state->suspended=true;
        h.game_services->vital_projection=state;
        h.trace<<"vitals projection suspended: "<<e.what()<<std::endl;
    }
}
inline Party members(const ChapterHost& h,unsigned& mask){
    Party party{};
    mask=0;
    for(unsigned i=0;i<party.size();++i){
        const auto& player=h.players.Slots()[i];
        if(!player.inventory_enabled)continue;
        const auto& v=player.combat_source.State().current;
        VitalProjection::check(v[1]==player.progress.effective.core[0] && v[3]==player.progress.effective.core[2]);
        party[i]={player.combat_source.Role().words[4],v[1],v[3],v[58],v[77],v[60]};
        mask|=1u<<i;
    }
    return party;
}
inline bool early(ChapterHost& h){
    const auto* rule=interaction::current;
    if(!rule || !rule->refillFirst)return false;
    if(!rule->projectVitals)return true; // isolated legacy branch
    if(!interaction::vitalOwner || !h.game_services)return false;
    try{
        const auto owner=interaction::vitalOwner();
        if(owner.package.empty() || owner.signer.empty())return false;
        auto& state=h.game_services->vital_projection;
        if(!state){
            state=std::make_shared<VitalProjection>();
            state->owner=owner;
        }
        if(state->suspended || state->owner.package!=owner.package || state->owner.signer!=owner.signer)return false;
        unsigned mask{};
        const auto party=members(h,mask);
        auto next=*state;
        next.reserve(party,mask);
        if(next.active()){
            // Check compatibility with every existing record of this author
            // before changing any live field. Never publish this dry run.
            auto trial=h.save_layers;
            if(trial.snapshot.empty())trial.snapshot="preflight";
            next.stage(trial,party);
        }
        state->claims=next.claims;
        return true;
    }catch(const std::exception& e){
        h.trace<<"vitals projection deferred to native close: "<<e.what()<<std::endl;
        return false;
    }
}
inline void completed(ChapterHost& h){
    if(auto* state=active(h)){
        unsigned mask{};
        const auto party=members(h,mask);
        state->settle(party,mask);
        h.trace<<"vitals projection native close pending="<<state->active()<<std::endl;
    }
}
} // namespace pal4::portable::chapter_vitals
