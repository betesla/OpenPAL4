#pragma once
#if __has_include("core/combat/formation_rules.h")
#include "core/combat/formation_rules.h"
#else
#include "formation_rules.h"
#endif

namespace pal4::portable::formation_detail {
using Positions=std::array<std::array<float,3>,6>;
// Borrow only while binding a new combat actor to its stage. Motion and
// model cache each take a value copy, so a subsequent menu choice (or host
// unload) cannot move the return point of an already staged actor.
struct PoseLease {
    const PlayerRoster* players{};
    unsigned seats{};
    Positions positions{kCombatPlayerFormation};
    static inline thread_local const PoseLease* active{};
    void publish(const PlayerRoster& owner,unsigned count,const Positions& table){
        players=&owner;seats=count;positions=table;active=this;
    }
    void reset(){if(active==this)active=nullptr;players=nullptr;}
    ~PoseLease(){reset();}
};
inline Positions CapturePositions(){
    const auto* p=PoseLease::active;
    if(p && p->players==selection.owner && p->seats==selection.rules.limit &&
       !selection.rules.Temporary() && selection.rules.guests.empty())return p->positions;
    return kCombatPlayerFormation;
}
}
