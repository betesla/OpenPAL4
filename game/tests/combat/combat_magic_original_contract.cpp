#include "core/combat/stats_actors.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_magic_actions.h"
#include "core/combat/combat_magic_actor_events.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_normal_attack_probability.h"
#include "core/combat/combat_physical_services.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_player_state_events.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_damage_provider.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_stunt_actor_events.h"
#include "core/combat/combat_task_queue.h"
#include "core/effects/effect_playback.h"
#include "core/combat/original_combat_data.h"
#include "core/scripting/native_script_event_router.h"
#include <functional>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace pal4::portable {
void TestOriginalMagicContract(CombatStartOwner& start,ChapterCombatSystemOwner& system,CombatSkillExecution& execution,
    CombatSkillSystemOwner& skills,CombatAttackActions& attacks,CombatCommandSelection& commands,CombatTargetCommandOwner& targets,CombatPhysicalServices& physical,EffectPlayback& effects,
    ChapterCombatStatsActors& stats,CombatActorActionEvents& actor_events,CombatPlayerStateEvents& player_events,
    CombatMonsterStateEvents& monster_events,ICombatNormalAttackActorServices& actor_services,ICombatReactionTasks& reactions,
    CombatActorEffectOwner& actor_effects,CombatActorStartMotion& motion,CombatDeadTaskDomain& deaths,
    const CombatFormulaCatalog& formulas,const OriginalCombatData& data,pal4::NativeScriptEventRouter& router,float& scale,
    const std::function<void(float)>& advance){
    auto check=[](bool b,const char* why){if(!b)throw std::runtime_error(why);};
    auto* stage=start.StageEntry();check(stage && !stage->PlayerStage().empty() && !stage->Stage().empty() && bool(advance),"Magic contract requires real staged actors and frame");
    auto& actors=start.Registry();auto& queue=attacks.TaskQueue();check(!queue.Count(),"Magic contract queue is not idle");
    CombatSkillDamageProvider damage(execution,skills,actors,start.Roster(),formulas);
    CombatActorStateQueries states(execution);CombatStuntActorEvents unused_stunt(actors,execution,stats,actor_services);
    CombatMagicActorEvents magic_events(actors,execution,stats,actor_services);CombatNormalAttackProbability probability(actors,formulas,skills);
    unsigned impact_count{},cast_count{};std::uint32_t observed_skill{};
    CombatStuntActionDependencies common{system,actors,skills,execution,actor_events,unused_stunt,player_events,monster_events,actor_services,reactions,actor_effects,motion,states,effects,attacks.MessageActions(),physical.Messages(),router,queue,data,scale,
        [&](auto actor){actors.Player(actor).Cache().RestoreRequestedModel(router,[&]{(void)skills.SkillSystemAddress();});},
        [&](auto actor,auto flags){motion.Update(actor,flags);},[&](auto actor,auto cause){return deaths.Create(actor,cause);},
        [&](auto dead,auto next,auto& owner){deaths.AttachSuccessor(dead,next,owner);},[&](auto dead){deaths.Cancel(dead);},
        [&](auto task){return queue.Register(task);},[&](auto,auto skill,auto){++impact_count;observed_skill=skill;},{}};
    CombatMagicActions magic({std::move(common),magic_events,probability,*stage,formulas});
    commands.BindMagic([&](auto id){const auto it=data.magic.find(static_cast<std::int32_t>(id));if(it==data.magic.end())return false;const auto* skill=it->second.Find("ATTACHED_SKILL");return skill && data.skills.contains(static_cast<std::int32_t>(std::get<std::uint32_t>(*skill)));},[&](auto id){return std::get<std::uint32_t>(*data.magic.at(static_cast<std::int32_t>(id)).Find("TARGET"));},[&](auto id){return std::get<std::uint32_t>(*data.magic.at(static_cast<std::int32_t>(id)).Find("AI_CMD_TYPE"));});
    attacks.BindMagicCommand([&](auto id){return data.magic.contains(static_cast<std::int32_t>(id));},[&](auto id,auto source,auto target){return magic.Create(id,source,target);},[&](auto task){return magic.Owns(task);},[&](auto task){magic.Discard(task);});
    struct Unbind{CombatCommandSelection& commands;CombatAttackActions& attacks;~Unbind(){attacks.UnbindMagicCommand();commands.UnbindMagic();}} unbind{commands,attacks};
    struct Cleanup{CombatTaskQueue& queue;~Cleanup(){try{queue.Clear();}catch(...){std::terminate();}}} cleanup{queue};
    const auto event=router.Subscribe(router.Key("ae_cast_magic"),1u,[&](std::uint32_t payload){if(stats.OwnsCurrentPayload(payload))++cast_count;});
    struct Unsubscribe{pal4::NativeScriptEventRouter& router;std::uint32_t event;~Unsubscribe(){(void)router.Unsubscribe(event);}} subscription{router,event};
    auto run=[&](std::uint32_t source,std::uint32_t target,std::uint32_t magic_id,std::uint32_t skill,std::int32_t cost){
        const auto hp=[&](std::uint32_t actor){return actors.Kind(actor)==CombatActorKind::player?actors.Player(actor).CurrentStat(7u):actors.Monster(actor).CurrentStat(7u);};
        const auto mp=[&](std::uint32_t actor){return actors.Kind(actor)==CombatActorKind::player?actors.Player(actor).CurrentStat(9u):actors.Monster(actor).CurrentStat(9u);};
        const auto initial_hp=hp(target),initial_mp=mp(source);check(initial_mp>=cost,"Magic fixture actor lacks actual MP");
        const auto source_leases=actors.BorrowCount(source),target_leases=actors.BorrowCount(target);
        const auto before_cast=cast_count,before_impact=impact_count;
        std::uint32_t task{};
        if(actors.Kind(source)==CombatActorKind::player){
            commands.DispatchMagic(source,magic_id);check(targets.Active(),"Magic command did not request target selection");targets.Select(target);targets.Confirm();
            const auto owned=attacks.OwnedChild(source);check(owned && magic.Owns(owned) && queue.Count()==1u,"Magic command did not create queue and owned tasks");
            const auto repeat=attacks.CreateRepeatFollowup(source);check(repeat && magic.Owns(repeat),"Magic repeat did not create a real Magic task");attacks.DiscardRepeatFollowup(repeat);
        }else task=magic.Create(magic_id,source,target);
        struct Pending{CombatMagicActions& owner;CombatTaskQueue& queue;std::uint32_t task;~Pending(){if(task && owner.Owns(task) && !queue.Contains(task))owner.Cancel(task);}} pending{magic,queue,task};
        if(task)check(queue.Register(task)==task,"Magic contract registration failed");unsigned frames{};
        while(queue.Count() && frames<1800u){advance(1.f/60.f);++frames;}
        check(!queue.Count() && !magic.Owns(task),"Magic task did not complete naturally");
        check(cast_count==before_cast+1u && mp(source)==initial_mp-cost,"Magic cast event or MP cost differs");
        check(impact_count>before_impact && observed_skill==skill,"Magic target effect did not trigger attached Skill");
        check(hp(target)<initial_hp,"Magic contract did not observe actual target HP loss");
        std::cout<<"original Magic="<<magic_id<<" Skill="<<skill<<" source="<<source<<" target="<<target<<" MP="<<initial_mp<<"->"<<mp(source)<<" HP="<<initial_hp<<"->"<<hp(target)<<" frames="<<frames
                 <<" source_leases="<<source_leases<<"->"<<actors.BorrowCount(source)<<" target_leases="<<target_leases<<"->"<<actors.BorrowCount(target)<<'\n';
    };
    const auto* selection=std::getenv("PAL4_TEST_ORIGINAL_MAGIC_ID");
    if(!selection)run(stage->PlayerStage().front(),stage->Stage().front(),5000u,7500u,15);
    else{
        const std::string chosen(selection);check(chosen=="5702" || chosen=="5701","unsupported original Monster Magic contract");
        const auto magic_id=chosen=="5702"?5702u:5701u;const auto monster_id=chosen=="5702"?2580:2602;
        std::uint32_t source{};for(const auto id:stage->Stage())if(actors.Monster(id).Id()==monster_id){source=id;break;}
        check(source!=0u,"original Monster Magic caster is absent");
        const auto* learned=actors.Monster(source).BaseProperties().Find("MONSTER_MAGIC_1");
        check(learned && std::holds_alternative<std::uint32_t>(*learned) && std::get<std::uint32_t>(*learned)==magic_id,"original Monster does not own Magic");
        const auto& row=data.magic.at(static_cast<std::int32_t>(magic_id));
        const auto word=[&](const char* name){const auto* field=row.Find(name);if(!field || !std::holds_alternative<std::uint32_t>(*field))throw std::logic_error("original Monster Magic numeric field");return std::get<std::uint32_t>(*field);};
        const auto text=[&](const char* name){const auto* field=row.Find(name);if(!field || !std::holds_alternative<std::string>(*field))throw std::logic_error("original Monster Magic text field");return std::get<std::string>(*field);};
        check(word("TARGET")== (magic_id==5702u?2u:4u) && word("ATTACHED_SKILL")== (magic_id==5702u?7702u:7701u) && word("CONSUMED_MP")==30u &&
            text("TARGET_EF")== (magic_id==5702u?"H_XS019":"H_XS021") && text("TARGET_BIND")== (magic_id==5702u?"hook_ef_pos":"hook_area"),"original Monster Magic record differs");
        run(source,stage->PlayerStage().front(),magic_id,magic_id==5702u?7702u:7701u,30);
    }
    queue.Clear();magic.Close();
}
}
