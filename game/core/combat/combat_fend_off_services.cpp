#include "core/combat/combat_fend_off_services.h"
#include "core/characters/actor_playback.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_physical_services.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_action_task_operations.h"
#include "core/effects/effect_handle.h"
#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace pal4::portable {
struct CombatFendOffServices::Impl final : ICombatActionTaskRuntime {
    CombatActorRegistry& actors;ChapterCombatSystemOwner& system;CombatSkillSystemOwner& skills;
    CombatPhysicalServices& physical;EffectPlayback& effects;float& scale;
    std::function<void(std::uint32_t,std::uint32_t)> refresh;
    std::map<std::uint32_t,std::unique_ptr<CombatAnimationCommandOwner>> commands;
    Impl(CombatActorRegistry& a,ChapterCombatSystemOwner& s,CombatSkillSystemOwner& k,
         CombatPhysicalServices& p,EffectPlayback& e,float& f,std::function<void(std::uint32_t,std::uint32_t)> r)
        :actors(a),system(s),skills(k),physical(p),effects(e),scale(f),refresh(std::move(r)){
        if(!refresh)throw std::invalid_argument("Combat FendOff motion owner is required");
        if(!physical.Uses(actors,system,effects))throw std::invalid_argument("Combat FendOff requires the physical actors, System and effect group");
    }
    ~Impl(){if(!commands.empty())std::terminate();}
    std::uint32_t Actor(std::uint32_t address) const {
        if(address<0x80001000u || (address&0xfffu))throw std::invalid_argument("Combat FendOff actor address");
        const auto id=(address-0x80000000u)/0x1000u;if(!actors.Contains(id))throw std::out_of_range("retired Combat FendOff actor");return id;
    }
    ActorPlayback& PlaybackFor(std::uint32_t id){return actors.Kind(id)==CombatActorKind::player?actors.Player(id).Playback():actors.Monster(id).Playback();}
    ActorPlayback* PlaybackIfPresent(std::uint32_t actor){
        if(actors.Kind(actor)==CombatActorKind::player){
            auto& player=actors.Player(actor);
            return player.HasModelChild()?&player.Playback():nullptr;
        }
        auto& monster=actors.Monster(actor);
        return monster.HasModelChild()?&monster.Playback():nullptr;
    }
    CombatAnimationCommandOwner& Slot(std::uint32_t slot){
        for(auto& [task,owner]:commands)if(slot>=task+96u && slot<task+216u && (slot-task-96u)%24u==0u)return *owner;
        throw std::out_of_range("foreign Combat FendOff effect slot");
    }
    std::uint32_t ReadWord(std::uint32_t a) override{return system.Memory().ReadDword(a);}
    std::uint8_t ReadByte(std::uint32_t a) override{return system.Memory().ReadByte(a);}
    std::string ReadCString(std::uint32_t a) override {std::string s;for(std::uint32_t i=0;i<256u;++i){const auto c=system.Memory().ReadByte(a+i);if(!c)return s;s.push_back(static_cast<char>(c));}throw std::length_error("Combat FendOff action name");}
    std::uint32_t SkillSystem() override{return skills.SkillSystemAddress();}
    std::uint32_t GlobalSystem() override{throw std::logic_error("Combat FendOff global system getter is unavailable");}
    void PrepareActionServices() override{(void)skills.SkillSystemAddress();}
    void SetActorTarget(std::uint32_t,std::uint32_t,std::uint8_t) override{throw std::logic_error("FendOff message does not set a target");}
    void StartActorAction(std::uint32_t address,std::uint32_t header,std::uint32_t mode) override {
        if(mode)throw std::invalid_argument("Combat FendOff action mode");
        const auto id=Actor(address);
        if(!PlaybackIfPresent(id))return;
        const auto name=ReadCString(ReadWord(header+4u));
        if(actors.Kind(id)==CombatActorKind::player)actors.Player(id).Cache().PlayAction(name,0,[&]{(void)skills.SkillSystemAddress();});
        else actors.Monster(id).ModelBinding().PlayAction(name,0,[&]{(void)skills.SkillSystemAddress();});
    }
    std::string GetAnimationName(std::uint32_t a) override{
        const auto* playback=PlaybackIfPresent(Actor(a));
        return playback?std::string(playback->Action()):std::string{};
    }
    std::int32_t GetAnimationFlag(std::uint32_t a) override{
        const auto* playback=PlaybackIfPresent(Actor(a));
        return !playback || playback->Completed()?1:0;
    }
    int CompareInsensitive(std::string_view a,std::string_view b) override {
        if(a.size()!=b.size())return 1;
        for(std::size_t i=0;i<a.size();++i)if(std::tolower(static_cast<unsigned char>(a[i]))!=std::tolower(static_cast<unsigned char>(b[i])))return 1;
        return 0;
    }
};
CombatFendOffServices::CombatFendOffServices(CombatActorRegistry& a,ChapterCombatSystemOwner& s,
    CombatSkillSystemOwner& k,CombatPhysicalServices& p,EffectPlayback& e,float& f,
    std::function<void(std::uint32_t,std::uint32_t)> refresh)
    :impl_(std::make_unique<Impl>(a,s,k,p,e,f,std::move(refresh))){}
CombatFendOffServices::~CombatFendOffServices()=default;
void CombatFendOffServices::SyncAttachments(){for(auto& [task,owner]:impl_->commands){(void)task;owner->SyncAttachments();}}
void CombatFendOffServices::RefreshMotion(std::uint32_t actor,std::uint32_t flag){if(flag || !impl_->actors.Contains(actor))throw std::invalid_argument("Combat FendOff motion actor or flag");impl_->refresh(actor,flag);}
ICombatMessageActionServices& CombatFendOffServices::MessageServices(std::uint32_t){return *this;}
ActorPlayback& CombatFendOffServices::Playback(std::uint32_t actor){return impl_->PlaybackFor(actor);}
ActorPlayback* CombatFendOffServices::AnimationPlayback(std::uint32_t actor){return impl_->PlaybackIfPresent(actor);}
void CombatFendOffServices::BeginEffects(std::uint32_t task){auto& p=*impl_;if(p.commands.contains(task))throw std::logic_error("Combat FendOff effect task already exists");p.commands.emplace(task,std::make_unique<CombatAnimationCommandOwner>(p.system.Memory(),p.actors,p.effects,p.scale,task,CombatAnimationTaskKind::message));}
void CombatFendOffServices::ReleaseEffects(std::uint32_t task){auto& p=*impl_;const auto i=p.commands.find(task);if(i==p.commands.end())throw std::out_of_range("foreign Combat FendOff effect task");i->second->ReleaseTask(task);p.commands.erase(i);}
bool CombatFendOffServices::OwnsEffectEvent(std::uint32_t token)const{return impl_->physical.OwnsEffectEvent(token);}
std::uint8_t CombatFendOffServices::PlayAction(std::uint32_t task,std::uint32_t actor,std::string_view action){
    auto& p=*impl_;if(p.Actor(p.ReadWord(task+60u))!=actor)throw std::invalid_argument("Combat FendOff action identity");
    if(p.CompareInsensitive(p.ReadCString(p.ReadWord(task+68u)),action)!=0)throw std::invalid_argument("Combat FendOff action text");
    return CombatActionTaskOperations::ProcessAction(task,p);
}
bool CombatFendOffServices::AnimationComplete(std::uint32_t task,std::uint32_t actor,std::string_view){
    auto& p=*impl_;if(p.Actor(p.ReadWord(task+60u))!=actor)throw std::invalid_argument("Combat FendOff animation identity");
    return CombatActionTaskOperations::IsAnimationComplete(task,p);
}
bool CombatFendOffServices::EffectSlotActive(std::uint32_t slot){return impl_->Slot(slot).SlotActive(slot);}
void CombatFendOffServices::HandleEffectEvent(std::uint32_t slot,std::uint32_t,bool active){if(active)throw std::invalid_argument("Combat FendOff stop effect mode");impl_->Slot(slot).ReleaseSlot(slot);}
std::uint32_t CombatFendOffServices::ProcessCommand(std::uint32_t task,std::string_view name){impl_->commands.at(task)->Process(task,name);return 0u;}
std::uint32_t CombatFendOffServices::ProcessEffectMessage(std::uint32_t task,std::uint32_t first,std::uint32_t second,std::uint32_t){(void)impl_->commands.at(task);EffectSystemHandleWords local{first,second};EffectHandle::ResetThunk(local);return 0u;}
}
