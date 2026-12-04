#include "core/combat/player_fled.h"
#include "core/combat/stats_actors.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include "core/scripting/native_script_event_router.h"
#include <iostream>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
// Destructive diagnostic: requires a fresh actual encounter and its owners.
void TestChapterCombatPlayerFledOriginal(ChapterCombatSystemOwner& system,CombatStartOwner& start,
    CombatSkillExecution& skills,CombatSystemManagerEvents& manager,CombatActorActionEvents& actions,
    ChapterCombatStatsActors& stats,NativeScriptEventRouter& router){
    auto* stage=start.StageEntry();
    if(!stage || stage->PlayerStage().empty() || system.Frame().phase<2u || system.Frame().phase>5u)
        throw std::logic_error("Player Fled fixture requires an active original encounter");
    const auto actor=stage->PlayerStage().front();std::vector<unsigned> order;
    const auto a=router.Subscribe(router.Key("ae_state_changed"),1u,[&](std::uint32_t token){
        if(actions.OwnsCurrentPayload(token) && actions.Actor(token)==actor)order.push_back(1u);
    });
    const auto b=router.Subscribe(router.Key("ae_fleed"),1u,[&](std::uint32_t token){
        if(stats.OwnsCurrentPayload(token) && stats.Actor(token)==actor)order.push_back(2u);
    });
    const auto c=router.Subscribe(router.Key("combat_over"),3u,[&](std::uint32_t token){
        if(system.Memory().ReadDword(token)!=2u)throw std::logic_error("Player Fled result differs from original");
        order.push_back(3u);
    });
    struct Cleanup{NativeScriptEventRouter& r;std::uint32_t a,b,c;~Cleanup(){(void)r.Unsubscribe(a);(void)r.Unsubscribe(b);(void)r.Unsubscribe(c);}} cleanup{router,a,b,c};
    ChapterCombatPlayerFled fled(system,start,skills,manager,actions,stats,router);
    fled.Fled(actor);
    if(order!=std::vector<unsigned>{1u,2u,3u} || start.Registry().Player(actor).FacetState()!=6u)
        throw std::logic_error("original Player Fled state/event ordering differs");
    fled.Close();std::cout<<"original Player Fled: state6 -> ae_fleed -> combat_over2\n";
}
}
