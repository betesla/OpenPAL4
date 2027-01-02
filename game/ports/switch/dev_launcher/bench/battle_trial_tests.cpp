#include "battle_trial.h"
#include "../../../../app/combat/factory.h"

#include <stdexcept>

namespace {
using namespace pal4::switch_game::bench;
using pal4::sdl_game::CombatInputObservation;

void Check(bool ok,const char* reason){
    if(!ok)throw std::runtime_error(reason);
}

void Areas(){
    for(std::size_t i=0;i<battleAreas.size();++i){
        Check(CanonicalBattleArea(battleAreas[i])==battleAreas[i],"valid battle area");
        for(std::size_t j=0;j<i;++j)Check(battleAreas[i]!=battleAreas[j],"duplicate battle area");
    }
    Check(CanonicalBattleArea("m01")=="M01" && CanonicalBattleArea("m03B")=="M03B" &&
          CanonicalBattleArea("q02")=="Q02","canonical battle areas");
    for(const char* bad:{"","M1","Q04C","M20","M02B","M01.cpk"," M01","M01/","../M01","M01;","M01\n"})
        Check(CanonicalBattleArea(bad).empty(),"invalid battle area");
    Check(CanonicalBattleArea(std::string_view("M01\0",4)).empty(),"embedded NUL");
}

void Actors(){
    CombatInputObservation view;
    view.available=true;
    view.control_started=true;
    view.control_actor=100;
    view.system_phase=4;
    Check(!battle_detail::CommandReady(view),"empty combat");
    for(unsigned i=0;i<3;++i){
        auto& actor=view.actors.emplace_back();
        actor.actor=100+i;
        actor.player=i==0;
        actor.record_id=i?2501:101;
        actor.hp=10;
        actor.animation="idle";
    }
    Check(battle_detail::CommandReady(view),"M01 encounter");
    const auto reject=[&](auto change){
        auto other=view;
        change(other);
        Check(!battle_detail::CommandReady(other),"unverified encounter");
    };
    reject([](auto& v){v.available=false;});
    reject([](auto& v){v.system_phase=2;});
    reject([](auto& v){v.control_started=false;});
    reject([](auto& v){v.control_actor=101;});
    reject([](auto& v){v.actors[0].animation.clear();});
    reject([](auto& v){v.actors[1].animation.clear();});
    reject([](auto& v){v.actors[2].actor=101;});
    reject([](auto& v){v.actors[2].record_id=2510;});
    reject([](auto& v){v.actors[2].hp=0;});
    reject([](auto& v){v.actors.pop_back();});
}
}
int main(){
    Areas();
    Actors();
}
