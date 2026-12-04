#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/combat_physical_services.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_fend_off_services.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_monster_model.h"
#include "core/effects/effect_playback.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"
#include <functional>
#include <iostream>
#include <stdexcept>

namespace pal4::portable {
// Runs against already assembled original-data owners, without replacing RNG,
// reaction dispatch or damage. A real miss is reported as a failed hit contract.
void TestOriginalPhysicalFlow(CombatActorRegistry& registry,NativeScriptEventRouter& router,
    ChapterCombatStatsActors& stats,CombatActorActionEvents& events,CombatCommandSelection& commands,
    CombatTargetCommandOwner& targets,CombatAttackActions& attacks,CombatPhysicalServices& physical,
    CombatFendOffServices& fend,EffectPlayback& effects,const std::function<void()>& sync_actor_effects,
    ICombatNormalAttackActorServices& actor_services,RandomNumberGenerator& random,
    std::uint32_t source,std::uint32_t target){
    if(!sync_actor_effects)throw std::invalid_argument("original Physical fixture actor effect synchronization");
    if(registry.Kind(source)!=CombatActorKind::player || registry.Kind(target)!=CombatActorKind::monster)
        throw std::invalid_argument("original Physical fixture actor kinds");
    auto& source_playback=registry.Player(source).Playback();auto& target_playback=registry.Monster(target).Playback();
    const auto initial_hp=registry.Monster(target).CurrentStat(7u);if(initial_hp<=0)throw std::invalid_argument("original Physical fixture target health");
    unsigned impact{},critical{},missed{},ended{},deaths{};
    const auto hit=router.Subscribe(router.Key("ae_physical_attack"),1,[&](std::uint32_t token){
        if(stats.OwnsCurrentPayload(token) && stats.DecodeActorIdentity(token)==source)++impact;
    });
    const auto end=router.Subscribe(router.Key("ae_end_action"),1,[&](std::uint32_t token){
        if(events.OwnsCurrentPayload(token) && events.Actor(token)==source)++ended;
    });
    const auto critical_event=router.Subscribe(router.Key("ae_critical_attack"),1,[&](std::uint32_t token){
        if(stats.OwnsCurrentPayload(token) && stats.DecodeActorIdentity(token)==source)++critical;
    });
    const auto miss_event=router.Subscribe(router.Key("ae_attack_missed"),1,[&](std::uint32_t token){
        if(stats.OwnsCurrentPayload(token) && stats.DecodeActorIdentity(token)==source)++missed;
    });
    const auto death_event=router.Subscribe(router.Key("ae_become_dead"),1,[&](std::uint32_t token){
        if(stats.OwnsCurrentPayload(token) && stats.DecodeActorIdentity(token)==target)++deaths;
    });
    struct Guard{NativeScriptEventRouter& r;std::uint32_t a,b,c,d,e;~Guard(){(void)r.Unsubscribe(a);(void)r.Unsubscribe(b);(void)r.Unsubscribe(c);(void)r.Unsubscribe(d);(void)r.Unsubscribe(e);}} guard{router,hit,end,critical_event,miss_event,death_event};
    try{
        constexpr float step=1.0f/60.0f;
        const auto attack_once=[&]{
            const auto previous_end=ended;
            commands.DispatchAttack(source);targets.Select(target);targets.Confirm();
            for(unsigned frame=0;frame<1800u && (attacks.Queued() || ended==previous_end);++frame){
                source_playback.Advance(step);target_playback.Advance(step);
                sync_actor_effects();physical.SyncAttachments();fend.SyncAttachments();effects.Advance(step);attacks.Update(step);
            }
            if(ended==previous_end || attacks.Queued()!=0u)
                throw std::logic_error("original Physical action did not finish");
        };
        attack_once();
        const auto hp_after_first=registry.Monster(target).CurrentStat(7u);
        if(!(impact || critical) || hp_after_first>=initial_hp)
            throw std::logic_error("original Physical attack did not reach damage and EndAction");
        std::cout<<"Physical first: target_hp="<<initial_hp<<"->"<<hp_after_first
                 <<" physical_attack_events="<<impact<<" critical_attack_events="<<critical
                 <<" miss_events="<<missed<<" death_events="<<deaths<<" rng_index="<<random.Index()<<'\n';
        if(hp_after_first<=0){
            if(!deaths || registry.Monster(target).FacetState()!=4u)
                throw std::logic_error("original fatal attack did not finish real actor death");
            return;
        }
        if(!actor_services.ReadyForAction(source) || !actor_services.ReadyForAction(target))
            throw std::logic_error("original Physical second command actors are not ready");
        const auto first_impact=impact,first_critical=critical,first_missed=missed;
        attack_once();
        std::cout<<"Physical second: target_hp="<<hp_after_first<<"->"<<registry.Monster(target).CurrentStat(7u)
                 <<" physical_attack_events="<<(impact-first_impact)<<" critical_attack_events="<<(critical-first_critical)
                 <<" miss_events="<<(missed-first_missed)<<" death_events="<<deaths<<" rng_index="<<random.Index()<<'\n';
        if(registry.Monster(target).CurrentStat(7u)<=0 && (!deaths || registry.Monster(target).FacetState()!=4u))
            throw std::logic_error("original fatal attack did not finish real actor death");
    }catch(...){
        std::cerr<<"Physical observation: target_hp_before="<<initial_hp<<" target_hp_after="
                 <<registry.Monster(target).CurrentStat(7u)<<" physical_attack_events="<<impact
                 <<" critical_attack_events="<<critical<<" miss_events="<<missed
                 <<" end_action_events="<<ended<<" death_events="<<deaths<<" queued="<<attacks.Queued()<<'\n';
        throw;
    }
}
}
