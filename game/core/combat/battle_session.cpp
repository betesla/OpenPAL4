#include "core/combat/battle_session.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/end_borrowers.h"
#include "core/combat/game_stats.h"
#include "core/combat/stats_actors.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_death_lifecycle.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_frame_runtime.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_actor_start_factory.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/combat_death_state_reset.h"
#include "core/combat/combat_fend_off_services.h"
#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_manager_preview_events.h"
#include "core/combat/combat_miss_actions.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_normal_attack_probability.h"
#include "core/combat/combat_physical_services.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_reaction_owner.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_stage_attack_selection.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/combat_task_queue.h"
#include "core/effects/effect_playback.h"
#include "core/base/random_number_generator.h"
#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>
namespace pal4::portable {
namespace {
struct MotionFields final:ICombatStatsMotionFields {
    CombatActorStateQueries& states;CombatSystemManagerEvents& manager;
    MotionFields(CombatActorStateQueries& s,CombatSystemManagerEvents& m):states(s),manager(m){}
    std::uint32_t SecondaryMotionState(std::uint32_t actor)override{return states.SecondaryState(actor);}
    std::uint32_t Metric832(std::uint32_t actor)override{return manager.TurnCount(actor);}
};
struct TargetVisuals final:ICombatTargetVisuals {
    CombatJointEventOwner& joint;
    CombatActorRegistry& registry;
    CombatActorStartMotion& motion;
    CombatActorEffectOwner& attachments;
    EffectPlayback& effects;
    bool enabled;
    EffectPlayback::Handle pick{},marker{};
    unsigned traceFrames{};

    static bool TraceEnabled(){
        static const bool trace=std::getenv("PAL4_TRACE_COMBAT_TARGETS")!=nullptr;
        return trace;
    }

    TargetVisuals(CombatJointEventOwner& joint,CombatActorRegistry& registry,
                  CombatActorStartMotion& motion,CombatActorEffectOwner& attachments,
                  EffectPlayback& effects,bool enabled)
        :joint(joint),registry(registry),motion(motion),attachments(attachments),
         effects(effects),enabled(enabled){}
    void SetSelected(std::uint32_t actor,bool selected)override{
        if(enabled){
            effects.Stop(pick);
            effects.Release(marker);
            traceFrames=0;
            if(selected){
                const bool player=registry.Kind(actor)==CombatActorKind::player;
                auto& model=player
                    ?registry.Player(actor).Cache().CurrentSceneModel()
                    :registry.Monster(actor).ModelBinding().SceneModel();
                const auto view=model.View();
                auto position=view.position;
                if(const auto box=ActorBindBox(view.actor))
                    position[1]+=box->maximum[1]*model.Scale()[1];
                position[1]+=20.f;
                const auto pickIssue=effects.SupportIssue("pick");
                if(pickIssue.empty()){
                    const auto attached=attachments.CreateNamed(actor,motion.ActorImage(actor),"pick","hook_ef_pos");
                    pick={attached.id,attached.owner};
                    if(!player){
                        const auto sphere=ActorBindSphere(view.actor);
                        if(sphere){
                            const auto scale=static_cast<float>(static_cast<double>((*sphere)[3])*.025);
                            effects.SetScale(pick,{scale,scale,scale});
                        }
                    }
                }
                if(effects.SupportIssue("OM03").empty())
                    marker=effects.CreateAt("OM03",position,1);
                if(TraceEnabled())std::clog<<"combat target actor="<<actor<<" pick="<<pick.id<<" marker="<<marker.id
                    <<" pick_issue="<<pickIssue<<'\n';
            }
        }
        (void)joint.EmitUiSelect(actor,selected);
    }
    void TracePlayback(){
        if(!TraceEnabled() || !effects.Contains(pick))return;
        ++traceFrames;
        if(traceFrames!=1u && traceFrames!=30u)return;
        std::clog<<"combat target playback frame="<<traceFrames<<' ';
        effects.WriteReport(std::clog,false);
        std::clog<<'\n';
    }
};
struct OwnedMemory final {
    ObjectMemory& memory;std::uint32_t token;
    explicit OwnedMemory(ObjectMemory& value):memory(value),token(memory.Allocate(80u)){if(!token)throw std::bad_alloc();}
    ~OwnedMemory(){(void)memory.Free(token);}
};
}
struct ChapterCombatBattleSession::Impl final {
    ChapterCombatBattleInputs in;CombatActorRegistry& registry;CombatStageEntry& stage;
    CombatSystemManagerEvents& manager;CombatSkillExecution& execution;CombatActorStartMotion& motion;
    CombatActorStateQueries states;MotionFields motion_fields;OwnedMemory owner;CombatStageAttackSelection selection;
    std::unique_ptr<ChapterCombatStatsActors> stats;std::unique_ptr<CombatManagerPreviewEvents> preview;
    std::unique_ptr<CombatActorActionEvents> actor_events;std::unique_ptr<CombatAttackActions> attacks;
    std::unique_ptr<CombatDeathStateReset> death_reset;std::unique_ptr<CombatActorDeathLifecycle> death_lifecycle;
    std::unique_ptr<CombatDeadTaskDomain> deaths;std::unique_ptr<CombatJointEventOwner> joint;
    std::unique_ptr<TargetVisuals> target_visuals;std::unique_ptr<CombatCommandSelection> commands;
    std::unique_ptr<CombatTargetCommandOwner> targets;std::unique_ptr<CombatReactionOwner> reaction;
    std::unique_ptr<CombatMissActions> reactions;std::unique_ptr<CombatPrimaryStateTransition> transition;
    std::unique_ptr<CombatNormalAttackActorServices> actor_services;std::unique_ptr<CombatNormalAttackProbability> probability;
    std::unique_ptr<CombatNormalAttackEffects> hit;float scale{1.f};
    std::unique_ptr<CombatPhysicalServices> physical;std::unique_ptr<CombatFendOffServices> fend;
    std::unique_ptr<CombatActorFrameRuntime> frame;std::unique_ptr<ChapterCombatEndBorrowers> borrowers;
    bool action_events_bound{},revive_bound{},protection_bound{},joint_bound{},identity_bound{},visuals_retired{},retired{},closed{};
    static CombatStageEntry& Stage(CombatStartOwner& start){
        auto* stage=start.StageEntry();
        if(!stage || stage->PlayerStage().empty() || stage->Stage().empty())
            throw std::logic_error("Combat battle requires both live staged rosters");
        return *stage;
    }
    explicit Impl(ChapterCombatBattleInputs value)
        :in(std::move(value)),registry(in.start.Registry()),stage(Stage(in.start)),manager(in.start.ManagerEvents()),
         execution(in.actors.Skills()),motion(in.actors.Motion()),states(execution),motion_fields(states,manager),owner(in.system.Memory()),selection(registry,stage){
        if(!in.queue.Uses(registry,in.skills) || in.queue.Count()!=0u || in.queue.IsDispatching() ||
           !in.update_player_activities || !in.update_monster_activities ||
           !in.retire_visuals || !in.actor_effects.Uses(registry) || &in.effect_manager.Effects()!=&in.effects)
            throw std::invalid_argument("Combat battle requires matching real queue, effects and visual owners");
        for(const auto actor:stage.PlayerStage())if(in.queue.ActorChild(actor))
            throw std::logic_error("Combat battle requires retired Player-owned tasks");
        try{
            stats=std::make_unique<ChapterCombatStatsActors>(in.start,in.system,in.game_stats,execution,in.router,motion_fields);
            preview=std::make_unique<CombatManagerPreviewEvents>(in.system,registry,*stats,in.effect_manager,in.router);
            actor_events=std::make_unique<CombatActorActionEvents>(registry,in.router,in.skills,execution,manager);
            stats->BindActorEvents(*actor_events);action_events_bound=true;
            execution.BindReviveEvent([this](std::uint32_t actor){
                (void)stats->DispatchActorEvent("ae_revive",actor);
            });revive_bound=true;
            in.queue.BindIdentityAction([this](std::uint32_t actor){
                actor_events->EndAction(actor,[this](auto id,auto flags){motion.Update(id,flags);});
            });identity_bound=true;
            attacks=std::make_unique<CombatAttackActions>(registry,in.skills,*actor_events,manager,in.system,in.router,owner.token,in.queue);
            stats->BindProtectionResolver([this](std::uint32_t token)->std::optional<std::uint32_t>{
                if(!attacks->OwnsProtectionPayload(token))return {};
                return attacks->ProtectionActor(token);
            });protection_bound=true;
            death_reset=std::make_unique<CombatDeathStateReset>(registry,execution,in.skills,in.actors.MonsterEvents(),
                [this](std::uint32_t actor,float alpha){
                    if(registry.Kind(actor)==CombatActorKind::player)registry.Player(actor).Cache().CurrentSceneModel().ResetAlphaAndQueue(alpha);
                    else registry.Monster(actor).ModelBinding().SceneModel().ResetAlphaAndQueue(alpha);
                });
            death_lifecycle=std::make_unique<CombatActorDeathLifecycle>(registry,execution,*actor_events,manager,*stats,*death_reset);
            deaths=std::make_unique<CombatDeadTaskDomain>(in.system,registry,execution,*actor_events,states,in.queue,*death_lifecycle,&in.effects);
            attacks->BindQuickDeathServices(
                [this](auto actor,auto target){return deaths->Create(actor,target);},
                [this](auto dead,auto next,auto& domain){deaths->AttachSuccessor(dead,next,domain);},
                [this](auto dead){deaths->Cancel(dead);});
            joint=std::make_unique<CombatJointEventOwner>(in.system.Memory(),registry,in.router);
            stats->BindJointEvents(*joint);joint_bound=true;
            target_visuals=std::make_unique<TargetVisuals>(*joint,registry,motion,in.actor_effects,
                in.effects,in.target_effects);
            commands=std::make_unique<CombatCommandSelection>(in.system.Memory(),registry,in.router,selection);
            targets=std::make_unique<CombatTargetCommandOwner>(in.system.Memory(),registry,stage,in.router,*commands,*target_visuals,owner.token,attacks->CommandRuntime(),states);
            reaction=std::make_unique<CombatReactionOwner>(registry,execution,*actor_events,*stats,
                [this](std::uint32_t id)->ActorPlayback&{return registry.Kind(id)==CombatActorKind::player?registry.Player(id).Playback():registry.Monster(id).Playback();},
                [this](std::uint32_t id,std::uint32_t flags){motion.Update(id,flags);});
            reactions=std::make_unique<CombatMissActions>(in.system,registry,in.skills,execution,*reaction,*stats,in.queue);
            reactions->BindWounded(states,*actor_events,in.sound,*deaths);reactions->BindFinalHit(in.effects,in.actor_effects);
            transition=std::make_unique<CombatPrimaryStateTransition>(registry,execution,in.skills,in.actors.MonsterEvents());
            actor_services=std::make_unique<CombatNormalAttackActorServices>(registry,execution,states,manager,*transition);
            probability=std::make_unique<CombatNormalAttackProbability>(registry,in.formulas,in.skills,in.physical_damage);
            hit=std::make_unique<CombatNormalAttackEffects>(registry,in.system,execution,*probability,*stats,*actor_services,*reactions);
            CombatPhysicalActionServices services;
            services.refresh_motion=[this](auto actor,auto flags){motion.Update(actor,flags);};
            services.formation_position=[this](auto actor){return motion.FormationPosition(actor);};
            services.set_turn_property=[this](auto actor,auto value){death_reset->SetTurnProperty(actor,value);};
            services.react_attack=[this](auto actor,auto other){(void)stats->DispatchActorEvent("ae_react_attack",actor,other);};
            services.joint_respond=[this](auto actor,auto other){(void)joint->EmitJointRespond(actor,other);};
            services.wounded=[this](auto victim,auto cause){return reactions->CreateWounded(victim,cause);};
            physical=std::make_unique<CombatPhysicalServices>(registry,stage,in.system,in.formulas,in.sound,*hit,execution,states,manager,in.effects,scale,in.router,[this]{return in.random.Next();},std::move(services));
            physical->Bind(*attacks);
            fend=std::make_unique<CombatFendOffServices>(registry,in.system,in.skills,*physical,in.effects,scale,
                [this](auto actor,auto flags){motion.Update(actor,flags);});
            reactions->BindFendOff(states,*actor_events,*deaths,attacks->MessageActions(),*fend);
            frame=std::make_unique<CombatActorFrameRuntime>(registry,stage,in.renderer,in.update_player_activities,in.update_monster_activities,
                [this](float elapsed){attacks->Update(elapsed);});
            borrowers=std::make_unique<ChapterCombatEndBorrowers>(*reactions,*deaths,*reaction,*preview,*stats,*targets);
            borrowers->BindVisualRetirement([this]{
                UnbindStatsOwners();
                if(!visuals_retired){in.retire_visuals();visuals_retired=true;}
            });
        }catch(...){try{Close();}catch(...){std::terminate();}throw;}
    }
    // Normal Combat end can retire borrowers directly, before Session::Retire.
    // Keep every borrowed event owner bound through task cleanup, then release
    // them before stats Close on both normal and partial-construction paths.
    void UnbindStatsOwners(){
        if(revive_bound){execution.UnbindReviveEvent();revive_bound=false;}
        if(protection_bound){stats->UnbindProtectionResolver();protection_bound=false;}
        if(action_events_bound){stats->UnbindActorEvents(*actor_events);action_events_bound=false;}
        if(joint_bound){stats->UnbindJointEvents(*joint);joint_bound=false;}
    }
    void Retire(){
        if(retired)return;
        in.queue.Clear();
        if(identity_bound){in.queue.UnbindIdentityAction();identity_bound=false;}
        if(borrowers)borrowers->Retire();
        else{
            if(targets)targets->Close();
            if(reactions)reactions->Close();
            if(deaths)deaths->Close();
            if(reaction)reaction->Close();
            if(preview)preview->Close();
            UnbindStatsOwners();
            if(stats)stats->Close();
        }
        retired=true;
    }
    void Close(){if(closed)return;Retire();closed=true;}
    ~Impl(){try{Close();}catch(...){std::terminate();}}
};
ChapterCombatBattleSession::ChapterCombatBattleSession(ChapterCombatBattleInputs inputs):impl_(std::make_unique<Impl>(std::move(inputs))){}
ChapterCombatBattleSession::~ChapterCombatBattleSession()=default;
void ChapterCombatBattleSession::AdvanceActors(float elapsed){if(impl_->retired)throw std::logic_error("Combat battle is retired");impl_->frame->Advance(elapsed);}
void ChapterCombatBattleSession::SyncAttachments(){if(impl_->retired)throw std::logic_error("Combat battle is retired");impl_->in.actor_effects.SyncAttachments();impl_->physical->SyncAttachments();impl_->fend->SyncAttachments();impl_->target_visuals->TracePlayback();}
void ChapterCombatBattleSession::RetireBorrowers(){impl_->Retire();}
void ChapterCombatBattleSession::Close(){impl_->Close();}
ChapterCombatStatsActors& ChapterCombatBattleSession::Stats(){return *impl_->stats;}
CombatActorStateQueries& ChapterCombatBattleSession::States(){return impl_->states;}
CombatActorActionEvents& ChapterCombatBattleSession::ActorEvents(){return *impl_->actor_events;}
CombatJointEventOwner& ChapterCombatBattleSession::Joint(){return *impl_->joint;}
CombatAttackActions& ChapterCombatBattleSession::Attacks(){return *impl_->attacks;}
CombatCommandSelection& ChapterCombatBattleSession::Commands(){return *impl_->commands;}
CombatTargetCommandOwner& ChapterCombatBattleSession::Targets(){return *impl_->targets;}
CombatDeadTaskDomain& ChapterCombatBattleSession::Deaths(){return *impl_->deaths;}
CombatMissActions& ChapterCombatBattleSession::Reactions(){return *impl_->reactions;}
CombatReactionOwner& ChapterCombatBattleSession::ReactionOwner(){return *impl_->reaction;}
CombatPhysicalServices& ChapterCombatBattleSession::Physical(){return *impl_->physical;}
CombatFendOffServices& ChapterCombatBattleSession::FendOff(){return *impl_->fend;}
CombatNormalAttackActorServices& ChapterCombatBattleSession::ActorServices(){return *impl_->actor_services;}
CombatDeathStateReset& ChapterCombatBattleSession::DeathReset(){return *impl_->death_reset;}
ICombatDeathLifecycle& ChapterCombatBattleSession::DeathLifecycle(){return *impl_->death_lifecycle;}
float& ChapterCombatBattleSession::FrameScale(){return impl_->scale;}
ChapterCombatEndBorrowers& ChapterCombatBattleSession::EndBorrowers(){return *impl_->borrowers;}
}
