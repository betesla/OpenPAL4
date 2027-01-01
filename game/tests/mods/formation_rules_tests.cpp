#include "core/combat/combat_dialog_property_callbacks.h"
#include "core/combat/formation_rules.h"

#include <iostream>

namespace {
using pal4::portable::CombatFormationRules;
using pal4::portable::kCombatPlayerFormation;
using U=std::uint32_t;

void Check(bool valid,const char* message) {
    if(!valid)throw std::runtime_error(message);
}
void Reject(CombatFormationRules rules) {
    try {rules.Validate();}
    catch(const std::invalid_argument&) {return;}
    throw std::runtime_error("invalid formation accepted");
}

struct Slots final:pal4::ICombatDialogPropertyRuntime {
    std::array<U,6> occupied{};
    U staged{};
    U ActorFromFacet(U actor) override {return actor;}
    std::int32_t ActorSlot(U) override {return 1;} // all want the same slot
    void GetProperties(U,std::array<U,6>& out) override {out=occupied;}
    std::uint8_t InitializeEffects(U actor,U slot) override {
        Check(slot<4 && !occupied[slot],"invalid or overlapping combat position");
        occupied[slot]=actor;
        ++staged;
        return 1;
    }
};

void Test() {
    const CombatFormationRules normal{};
    Check(normal.limit==3 && !normal.Temporary() && !normal.enemy_hud &&
          normal.Includes(0,true) && !normal.Includes(1,false),"legacy party changed");
    const CombatFormationRules challenge{1,{1002}};
    challenge.Validate();
    Check(challenge.Temporary() && !challenge.Includes(0,true) && challenge.Includes(1,false) &&
          !challenge.Includes(2,false),"temporary role selection changed base eligibility");
    const CombatFormationRules full{4,{1001,1002,1003,1004},true};
    full.Validate();
    for(U i=0;i<4;++i) {
        Check(full.Includes(i,false),"missing temporary player");
        for(U j=0;j<i;++j)Check(kCombatPlayerFormation[i]!=kCombatPlayerFormation[j],"coincident return poses");
    }
    Reject({0,{}}); Reject({5,{}}); Reject({1,{1001,1002}}); Reject({2,{1002,1002}});
    Reject({4,{1000}}); Reject({4,{1005}});
    for(U capacity=1;capacity<=4;++capacity) {
        Slots slots;
        for(U role=1001;role<=1004;++role)
            (void)pal4::CombatDialogPropertyCallbacks::HandleFormation(role,capacity,slots);
        Check(slots.staged==capacity,"incorrect live stage capacity");
        for(U slot=0;slot<6;++slot)
            Check(bool(slots.occupied[slot])==(slot<capacity),"unexpected stage occupancy");
    }
    Slots legacy;
    for(U actor=1;actor<=4;++actor)
        (void)pal4::CombatDialogPropertyCallbacks::HandlePrimary(actor,legacy);
    Check(legacy.staged==3 && !legacy.occupied[3],"original dialog default changed");
}
} // namespace

int main() try {
    Test();
    std::cout<<"1-4 player formation, reserve, temporary selection and invalid requests passed\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
