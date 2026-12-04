#include "core/combat/combat_ai_actions.h"
#include "core/combat/combat_ai_catalog.h"
#include "core/combat/combat_ai_decision.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_fend_off_services.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_monster_ready_owner.h"
#include "core/combat/combat_physical_services.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/combat/stats_actors.h"
#include "core/combat/system_owner.h"
#include "core/effects/effect_playback.h"
#include "core/resources/original_database.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"
#include <filesystem>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace pal4::portable {
// Runs before the Player attack fixture on the same live owners and RNG.
void TestOriginalMonsterAiFlow(const std::filesystem::path& game_data,ChapterCombatSystemOwner& system,
    CombatActorRegistry& registry,CombatActorStateQueries& states,CombatStageEntry& stage,
    CombatSystemManagerEvents& manager,CombatJointEventOwner& joint,CombatSkillExecution& execution,
    CombatSkillSystemOwner& skills,CombatAttackActions& attacks,CombatPhysicalServices& physical,
    CombatFendOffServices& fend,EffectPlayback& effects,ChapterCombatStatsActors& stats,
    CombatActorActionEvents& actor_events,NativeScriptEventRouter& router,RandomNumberGenerator& random,
    const std::function<void()>& sync_actor_effects,const std::function<void(std::uint32_t)>& start_turn){
    if(!sync_actor_effects || !start_turn || stage.Stage().size()<2u || stage.PlayerStage().empty())
        throw std::invalid_argument("original Monster AI fixture prerequisites");
    const auto db=ReadOriginalDatabasePackage(game_data);CombatAiCatalog catalog(db);
    CombatAiDecisionOwner decisions(catalog,registry,states,execution,stage,manager,
        [](std::uint32_t actor,std::string_view source,std::string_view,const AiActorStateLog& data){
            std::cout<<"AI state actor="<<actor<<" source="<<source<<" state="<<data.state<<'\n';
        },[](std::uint32_t id){std::cout<<"AI missing record="<<id<<'\n';});
    std::string_view selected;
    const auto combat_data=ReadOriginalCombatData(db);
    CombatAiActions ai(decisions,registry,states,attacks,execution,skills,stage,combat_data,
        [&](std::uint32_t actor,std::string_view,std::string_view message,std::uint8_t type,std::uint32_t team,std::uint32_t enemy){
            selected=message;std::cout<<"AI action actor="<<actor<<" type="<<unsigned(type)<<" team="<<team<<" enemy="<<enemy<<" branch="<<message<<" rng_index="<<random.Index()<<'\n';
        },[](std::uint32_t actor,std::string_view,std::string_view,std::uint32_t target){std::cout<<"AI target actor="<<actor<<" target="<<target<<'\n';});
    CombatMonsterReadyOwner ready(system,registry,states,joint,execution,stage,manager,router,ai);
    unsigned observed{};
    for(const auto source:stage.Stage()){
        if(registry.Monster(source).Id()!=2501)continue;
        ++observed;
        const auto player=stage.PlayerStage().front();const auto hp=registry.Player(player).CurrentStat(7u);
        unsigned hit{},critical{},miss{},ended{};selected={};
        const auto h=router.Subscribe(router.Key("ae_physical_attack"),1,[&](auto token){if(stats.OwnsCurrentPayload(token) && stats.DecodeActorIdentity(token)==source)++hit;});
        const auto c=router.Subscribe(router.Key("ae_critical_attack"),1,[&](auto token){if(stats.OwnsCurrentPayload(token) && stats.DecodeActorIdentity(token)==source)++critical;});
        const auto m=router.Subscribe(router.Key("ae_attack_missed"),1,[&](auto token){if(stats.OwnsCurrentPayload(token) && stats.DecodeActorIdentity(token)==source)++miss;});
        const auto e=router.Subscribe(router.Key("ae_end_action"),1,[&](auto token){if(actor_events.OwnsCurrentPayload(token) && actor_events.Actor(token)==source)++ended;});
        struct Guard{NativeScriptEventRouter& r;std::uint32_t h,c,m,e;~Guard(){(void)r.Unsubscribe(h);(void)r.Unsubscribe(c);(void)r.Unsubscribe(m);(void)r.Unsubscribe(e);}} guard{router,h,c,m,e};
        start_turn(source);
        if(!ai.LastActionPosted()){
            if(attacks.Queued()!=0u || manager.Progress(source)!=0.f)throw std::logic_error("original empty AI result did not reset progress");
            std::cout<<"AI result source="<<source<<" branch="<<selected<<" no_action=1 rng_index="<<random.Index()<<'\n';
            continue;
        }
        constexpr float step=1.f/60.f;
        for(unsigned frame=0;frame<1800u && (attacks.Queued() || !ended);++frame){
            for(const auto id:stage.PlayerStage())registry.Player(id).Playback().Advance(step);
            for(const auto id:stage.Stage())registry.Monster(id).Playback().Advance(step);
            sync_actor_effects();physical.SyncAttachments();fend.SyncAttachments();effects.Advance(step);attacks.Update(step);
        }
        std::cout<<"AI result source="<<source<<" branch="<<selected<<" hp="<<hp<<"->"<<registry.Player(player).CurrentStat(7u)<<" hit="<<hit<<" critical="<<critical<<" miss="<<miss<<" end="<<ended<<" rng_index="<<random.Index()<<'\n';
        if(selected.empty() || attacks.Queued() || !ended || !(hit || critical || miss))throw std::logic_error("original Monster AI attack did not finish real impact");
    }
    if(observed!=2u)throw std::logic_error("original M01 encounter did not contain two 2501 actors");
}
}
