#include "core/combat/combat_physical_services.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/combat/combat_normal_attack_processor.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/system_owner.h"
#include "core/characters/actor_playback.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_monster_model.h"
#include <map>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct CombatPhysicalServices::Impl {
    CombatActorRegistry& actors;ChapterCombatSystemOwner& system;EffectPlayback& effects;float& scale;NativeScriptEventRouter& router;
    CombatEffectMessageOwner messages;CombatNormalAttackProcessor normal;CombatPhysicalActionServices services;
    CombatAttackActions* bound{};
    std::map<std::uint32_t,std::unique_ptr<CombatAnimationCommandOwner>> commands;
    Impl(CombatActorRegistry& a,CombatStageEntry& stage,ChapterCombatSystemOwner& sys,
         const CombatFormulaCatalog& formulas,SoundServices& sound,ICombatNormalAttackEffects& hit,
         CombatSkillExecution& skills,CombatActorStateQueries& queries,CombatSystemManagerEvents& manager,
         EffectPlayback& effect,float& frame_scale,NativeScriptEventRouter& router,
         std::function<std::uint32_t()> random,CombatPhysicalActionServices provided)
        :actors(a),system(sys),effects(effect),scale(frame_scale),router(router),messages(sys.Memory(),effect,router),
         normal(a,stage,sys,formulas,sound,hit),services(std::move(provided)){
        BindCombatPhysicalStateServices(services,stage,formulas,queries,manager,std::move(random));
        services.normal_attack=&normal;services.skill_execution=&skills;
        services.playback=[this](std::uint32_t actor)->ActorPlayback&{
            return actors.Kind(actor)==CombatActorKind::player?actors.Player(actor).Playback():actors.Monster(actor).Playback();
        };
        services.begin_effects=[this](std::uint32_t task){
            if(commands.contains(task))throw std::logic_error("Combat physical effect owner already exists");
            commands.emplace(task,std::make_unique<CombatAnimationCommandOwner>(system.Memory(),actors,effects,scale,task));
        };
        services.command=[this](std::uint32_t task,std::string_view command){commands.at(task)->Process(task,command);};
        services.slot_active=[this](std::uint32_t slot){
            for(auto& [task,owner]:commands)if(slot>=task+96u && slot<task+216u && (slot-task-96u)%24u==0)return owner->SlotActive(slot);
            throw std::out_of_range("foreign Combat physical effect slot");
        };
        services.release_effects=[this](std::uint32_t task){auto it=commands.find(task);if(it==commands.end())throw std::out_of_range("foreign Combat physical effect owner");it->second->ReleaseTask(task);commands.erase(it);};
        services.owns_effect_event=[this](std::uint32_t token){return messages.OwnsEffectEvent(token);};
    }
    ~Impl(){if(!commands.empty())std::terminate();if(bound)bound->BindPhysicalServices({});}
};
CombatPhysicalServices::CombatPhysicalServices(CombatActorRegistry& a,CombatStageEntry& stage,ChapterCombatSystemOwner& system,
    const CombatFormulaCatalog& formulas,SoundServices& sound,ICombatNormalAttackEffects& hit,CombatSkillExecution& skills,
    CombatActorStateQueries& queries,CombatSystemManagerEvents& manager,EffectPlayback& effects,float& scale,
    NativeScriptEventRouter& router,std::function<std::uint32_t()> random,CombatPhysicalActionServices services)
    :impl_(std::make_unique<Impl>(a,stage,system,formulas,sound,hit,skills,queries,manager,effects,scale,router,std::move(random),std::move(services))){}
CombatPhysicalServices::~CombatPhysicalServices()=default;
void CombatPhysicalServices::Bind(CombatAttackActions& attacks){if(impl_->bound || !attacks.Uses(impl_->actors,impl_->system,impl_->router))throw std::logic_error("Combat physical services owner mismatch");attacks.BindPhysicalServices(impl_->services);impl_->bound=&attacks;}
bool CombatPhysicalServices::OwnsEffectEvent(std::uint32_t token)const noexcept{return impl_->messages.OwnsEffectEvent(token);}
CombatEffectMessageOwner& CombatPhysicalServices::Messages() noexcept{return impl_->messages;}
bool CombatPhysicalServices::Uses(const CombatActorRegistry& actors,const ChapterCombatSystemOwner& system,const EffectPlayback& effects)const noexcept{return &impl_->actors==&actors && &impl_->system==&system && &impl_->effects==&effects;}
void CombatPhysicalServices::SyncAttachments(){for(auto& [task,owner]:impl_->commands){(void)task;owner->SyncAttachments();}}
}
