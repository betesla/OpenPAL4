#include "../../app/combat/debug_report.h"
#include "../../app/combat/factory.h"
#include <sstream>
#include <stdexcept>
#include <string>

int main(){
    pal4::sdl_game::CombatInputObservation input;
    input.available=true;input.system_phase=4;input.control_actor=7;
    input.target_active=true;input.target_valid=true;input.target=8;
    pal4::sdl_game::CombatActorObservation actor;
    actor.actor=7;actor.record_id=101;actor.player=true;actor.hp=123;actor.action_progress=0.5f;
    input.actors.push_back(actor);input.tasks.push_back({9,7,true,false});
    std::ostringstream out;
    pal4::sdl_game::WriteCombatDebugReport(out,input,nullptr);
    const auto text=out.str();
    for(const auto* expected:{"\"world_available\":false","\"system_phase\":4",
        "\"target_valid\":true","\"id\":101","\"action_progress\":0.5",
        "\"task\":9","\"models\":[]"})
        if(text.find(expected)==std::string::npos)throw std::runtime_error(expected);
}
