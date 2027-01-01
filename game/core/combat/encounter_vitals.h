#pragma once
#include "core/combat/combat_health_state.h"
#include <array>
#include <bit>
#include <cstdint>
#include <stdexcept>

namespace pal4::portable {
// Issued only while a private encounter owns the exact scene slots. The VM
// cannot name a native address; a regular CSB recovery never enters here.
struct EncounterVitals {
    struct Member {const void* slot{};std::uint32_t role{};int hp{},mp{};bool copied{};};
    std::array<Member,4> members{};
    bool fullHp{},fullMp{};
    template<class Slots,class Ids>
    void bind(const Slots& slots,const Ids& ids,bool health,bool magic){
        *this={};fullHp=health;fullMp=magic;
        for(auto id:ids){
            auto& m=members.at(id-1001u);
            if(m.slot)throw std::invalid_argument("duplicate encounter member");
            m.slot=&slots.at(id-1001u);m.role=id;
        }
    }
    template<class State,class Progress>
    void initialize(const void* source,State& snapshot,Progress& progress){
        for(auto& m:members)if(m.slot && m.slot==source){
            auto& words=snapshot.current;
            if(fullHp){
                progress.hp=std::bit_cast<std::int32_t>(words[1]);
                if(progress.hp<=0)throw std::logic_error("invalid encounter maximum HP");
                words[58]=words[1];words[77]=static_cast<std::uint32_t>(CombatHealthState(progress.hp,progress.hp));
                progress.dead=false;
            }
            if(fullMp){
                progress.mp=std::bit_cast<std::int32_t>(words[3]);
                if(progress.mp<0)throw std::logic_error("invalid encounter maximum MP");
                words[60]=words[3];
            }
            m.hp=progress.hp;m.mp=progress.mp;m.copied=true;
            break;
        }
    }
};
inline thread_local EncounterVitals encounterVitals;
}
