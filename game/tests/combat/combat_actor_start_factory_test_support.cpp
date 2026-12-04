#include "combat_actor_start_factory_test_support.h"
#include "core/combat/combat_actor_start_factory.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_player_source_preparation.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_start_owner.h"
#include <stdexcept>

namespace pal4::portable {
namespace {void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}}
void VerifyCombatActorStartFactoryActive(CombatActorStartFactory& factory,CombatStartOwner& start,const PlayerRoster& players){
    auto& roster=start.Roster();auto& registry=start.Registry();auto* stage=start.StageEntry();
    Check(stage && !stage->Stage().empty() && !stage->PlayerStage().empty(),"factory did not stage both original actor groups");
    auto& skills=factory.Skills();auto& motion=factory.Motion();(void)factory.MonsterEvents();
    for(const auto& monster:roster.Monsters()){
        const auto identity=registry.Find(*monster);Check(identity.has_value(),"factory Monster identity missing");
        const auto slot=monster->Slot();const auto state=monster->ActorState();
        Check(state.base[82]==slot && state.current[82]==slot,"factory Monster slot mirrors differ");
        Check(monster->FacetState()==1u && skills.Property(*identity).ActorId()==*identity && motion.ActorImage(*identity),"factory Monster state/owners differ");
        Check(factory.RetainedActorLeases(*identity)==2u,"factory Monster property/stat leases differ");
    }
    for(const auto& player:roster.Players()){
        const auto& source=players.Slots().at(player.source_index);
        Check(CombatPlayerSourcePriority(players,player.source_index)==source.combat_source.State().current[82],"factory Scene Player source priority differs");
        const auto state=player.model->ActorState();
        Check(state.base[82]==player.position && state.current[82]==player.position,"factory Player slot mirrors differ");
        Check(player.model->FacetState()==1u && skills.Property(player.actor).ActorId()==player.actor && motion.ActorImage(player.actor),"factory Player state/owners differ");
        Check(factory.RetainedActorLeases(player.actor)==1u,"factory Player property lease differs");
    }
}
void VerifyCombatActorStartFactoryRetired(CombatActorStartFactory& factory,CombatStartOwner& start){
    Check(start.Registry().Size()==0u && !start.StageEntry(),"factory retirement left actor or stage owners");
    bool skills_closed=false,motion_closed=false,events_closed=false;
    try{(void)factory.Skills();}catch(const std::logic_error&){skills_closed=true;}
    try{(void)factory.Motion();}catch(const std::logic_error&){motion_closed=true;}
    try{(void)factory.MonsterEvents();}catch(const std::logic_error&){events_closed=true;}
    Check(skills_closed && motion_closed && events_closed,"factory services survived retirement");
}
}
