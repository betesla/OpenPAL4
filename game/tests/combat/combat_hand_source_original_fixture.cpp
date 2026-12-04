#include "core/combat/combat_player_equipment.h"
#include "core/scene/arena_source.h"
#include "core/effects/render_backend.h"
#include <memory>
#include <stdexcept>

namespace pal4::portable {
void TestCombatHandSourceBinding(RenderBackend& backend,const std::shared_ptr<ArenaSource>& actual_source){
    if(!actual_source)throw std::invalid_argument("Combat hand fixture requires actual leased source");
    CombatPlayerHandModels hands(backend);
    if(hands.HasSource())throw std::logic_error("new Combat hand factory unexpectedly has a source");
    bool rejected{};try{hands.UnbindSource();}catch(const std::logic_error&){rejected=true;}
    if(!rejected)throw std::logic_error("unbound Combat hand source was accepted");
    hands.BindSource(actual_source);
    if(!hands.HasSource())throw std::logic_error("Combat hand factory did not retain the source");
    rejected=false;try{hands.BindSource(actual_source);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)throw std::logic_error("duplicate Combat hand source was accepted");
    hands.UnbindSource();hands.BindSource(actual_source);hands.UnbindSource();
}
// Call only while a real Player's owned hand resources are still alive.
void TestCombatHandSourceStillBorrowed(CombatPlayerHandModels& hands){
    bool rejected{};try{hands.UnbindSource();}catch(const std::logic_error&){rejected=true;}
    if(!rejected || !hands.HasSource())throw std::logic_error("live Combat hand resource lost its source");
}
}
