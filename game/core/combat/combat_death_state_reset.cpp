#include "core/combat/combat_death_state_reset.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/characters/actor_manager_property_state.h"
#include "core/characters/actor_damage_event_setters.h"
#include "core/scripting/script_skill_collection.h"
#include <array>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kActor=0x1000u;
[[noreturn]] void Unbound(){throw std::logic_error("unsupported Combat death state reset path");}

class ResetRuntime final : public IScriptSkillListCleanupRuntime,
    public IActorManagerPropertyStateRuntime, public IActorDamageEventRuntime {
    CombatPropertyChainOwner& chain_;
    CombatActorRegistry& registry_;
    std::uint32_t actor_;
    bool player_;
    CombatSkillExecution& skills_;
    CombatMonsterStateEvents& events_;
    std::array<std::uint32_t,3> record_{};
    std::function<void(std::uint32_t,float)>& alpha_reset_;
    std::uint32_t turn_value_{};
public:
    ResetRuntime(CombatPropertyChainOwner& chain,CombatActorRegistry& registry,std::uint32_t actor,bool player,
                 CombatSkillExecution& skills,CombatMonsterStateEvents& events,std::function<void(std::uint32_t,float)>& alpha_reset,std::uint32_t turn_value=0u)
        :chain_(chain),registry_(registry),actor_(actor),player_(player),skills_(skills),events_(events),alpha_reset_(alpha_reset),turn_value_(turn_value){}
    bool Attached(){return player_?registry_.Player(actor_).HasModelChild():registry_.Monster(actor_).HasModelChild();}
    std::uint32_t State(std::uint32_t index) const {
        return (player_?registry_.Player(actor_).ActorState():registry_.Monster(actor_).ActorState()).current[index];
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==kActor+800u)return chain_.PropertyRoot();
        if(address==kActor+808u)return Attached()?1u:0u;
        if(address==0x8b631cu || address==0x8b5fc8u)return 1u;
        if(address>=0x200u && address<0x20cu && (address-0x200u)%4u==0u)return record_[(address-0x200u)/4u];
        Unbound();
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override{
        if(address>=kActor+632u && address<=kActor+664u && (address-kActor-632u)%4u==0u) {
            const auto index=(address-kActor-632u)/4u;
            if(player_)registry_.Player(actor_).WriteResetStateRaw(index,value);
            else registry_.Monster(actor_).WriteResetStateRaw(index,value);
            return;
        }
        if(address>=0x200u && address<0x20cu && (address-0x200u)%4u==0u){record_[(address-0x200u)/4u]=value;return;}
        Unbound();
    }
    std::uint8_t ReadByte(std::uint32_t) override{Unbound();}
    void WriteByte(std::uint32_t,std::uint8_t) override{Unbound();}
    std::uint32_t ResolveSkillRecord(std::uint32_t) override{Unbound();}
    std::uint32_t InvokeVirtual(std::uint32_t actor,std::uint32_t slot,std::span<const std::uint32_t> args) override {
        if(actor!=kActor || args.size()!=1u || (args[0]!=0u && !(slot==196u && args[0]==turn_value_)))Unbound();
        switch(slot){
        case 140u:return ActorManagerPropertyState::ProcessPropertyAction(actor,0u,*this);
        case 148u:return ActorManagerPropertyState::ProcessPropertyAction1(actor,0u,*this);
        case 156u:return ActorManagerPropertyState::ProcessPropertyAction2(actor,0u,*this);
        case 164u:return ActorManagerPropertyState::ProcessPropertyAction3(actor,0u,*this);
        case 180u:return ActorManagerPropertyState::ProcessPropertyAction5(actor,0u,*this);
        case 188u:return ActorManagerPropertyState::ProcessPropertyAction6(actor,0u,*this);
        case 196u:return ActorManagerPropertyState::ProcessPropertyAction7(actor,args[0],*this);
        case 204u:return ActorManagerPropertyState::ProcessPropertyAction8(actor,0u,*this);
        default:Unbound();
        }
    }
    std::uint32_t InvokePropertySlot(std::uint32_t property,std::uint32_t actor,std::uint32_t slot,std::uint32_t arg) override {
        if(actor!=kActor || property!=chain_.PropertyRoot() || (arg!=0u && !(slot==296u && arg==turn_value_)))Unbound();
        using Setter=std::int32_t(*)(std::uint32_t,std::uint32_t,IActorDamageEventRuntime&);
        const std::array<Setter,9> monster{ActorDamageEventSetters::SetState632,ActorDamageEventSetters::SetState636,ActorDamageEventSetters::SetState640,ActorDamageEventSetters::SetState644,ActorDamageEventSetters::SetState648,ActorDamageEventSetters::SetState652,ActorDamageEventSetters::SetState656,ActorDamageEventSetters::SetState660,ActorDamageEventSetters::SetState664};
        const std::array<Setter,9> player{ActorDamageEventSetters::SetCountState632,ActorDamageEventSetters::SetCountState636,ActorDamageEventSetters::SetCountState640,ActorDamageEventSetters::SetCountState644,ActorDamageEventSetters::SetCountState648,ActorDamageEventSetters::SetCountState652,ActorDamageEventSetters::SetCountState656,ActorDamageEventSetters::SetCountState660,ActorDamageEventSetters::SetCountState664};
        if(slot<240u || slot>304u || (slot-240u)%8u)Unbound();
        return static_cast<std::uint32_t>((player_?player:monster)[(slot-240u)/8u](actor,arg,*this));
    }
    std::int32_t ActorStateVirtual(std::uint32_t actor,std::uint32_t slot) override {
        if(actor!=kActor || slot<136u || slot>200u || (slot-136u)%8u)Unbound();
        return static_cast<std::int32_t>(chain_.QueryStatus((slot-136u)/8u));
    }
    void CleanupConditionalList(std::uint32_t actor,std::uint32_t id,std::uint32_t value) override {
        if(actor!=kActor || id<39u || id>47u || value!=0u)Unbound();
        skills_.CleanupConditionalSkills(actor_,id);
    }
    ActorPropertyHandle MakePropertyHandle(std::uint32_t group,std::uint32_t value) override {
        if(group==7u && value!=0u)return {false,0u}; // The original factory has no group 7 variants.
        if(value!=0u)Unbound();
        return {false,chain_.CreateStatus(group,value)};
    }
    std::uint32_t PropertyId(std::uint32_t property) override {
        if(property!=chain_.PropertyRoot())Unbound();
        // The chain owner handles both a matching root and matching successors.
        return 9u;
    }
    void DispatchProperty(std::uint32_t property,std::uint32_t actor,std::uint32_t event) override {
        if(property!=chain_.PropertyRoot() || actor!=kActor)Unbound();
        chain_.ResetStatusGroup(event);
    }
    std::uint32_t ActorMode(std::uint32_t actor) override {
        if(actor!=kActor)Unbound();
        return State(75u);
    }
    void NotifyPropertyChange(std::uint32_t,ActorPropertyHandle,ActorPropertyHandle) override{Unbound();}
    void RefreshPropertyCount(std::uint32_t,std::uint32_t) override{Unbound();}
    void BindProperty(std::uint32_t,std::uint32_t) override{Unbound();}
    std::uint8_t ReleaseProperty(std::uint32_t) override{Unbound();}
    void FinishProperty(std::uint32_t,std::uint32_t) override{Unbound();}
    bool HasBlockingObjectState(std::uint32_t) override{Unbound();}
    std::uint32_t CombatActorData() override{return 1u;}
    void SetClumpAlpha(float value,std::uint32_t queue) override{
        if(queue!=1u || !Attached() || !alpha_reset_)Unbound();
        alpha_reset_(actor_,value);
    }
    bool CheckReviveStatus(std::uint32_t) override{Unbound();}
    void ClearReviveStatus(std::uint32_t) override{Unbound();}
    std::uint32_t InvokeActorSlot48(std::uint32_t,std::uint32_t) override{Unbound();}
    void InvokeActorSlot68(std::uint32_t,std::uint32_t,std::uint32_t) override{Unbound();}
    void DispatchRevive(std::uint32_t) override{Unbound();}
    void InvokeActorSlot272(std::uint32_t,std::uint32_t) override{Unbound();}
    std::uint32_t InvokeActorSlot168(std::uint32_t) override{Unbound();}
    std::uint32_t TemporaryRecord() override{return 0x200u;}
    std::uint32_t EventRouter() override{return 1u;}
    void DispatchEvent(std::uint32_t router,std::uint32_t key,std::uint32_t token,std::uint32_t mode) override{
        if(router!=1u || key!=1u || token!=0x200u || mode!=1u || record_[0]!=kActor+716u || record_[1]>8u)Unbound();
        events_.EmitStateChange(actor_,record_[1],static_cast<std::int32_t>(record_[2]),
                                static_cast<std::int32_t>(chain_.QueryStatus(record_[1])));
    }
    void ResetTemporaryHandle(std::uint32_t&,std::uint32_t&) override{Unbound();}
    std::int32_t ActorIntVirtual(std::uint32_t,std::uint32_t,std::uint32_t) override{Unbound();}
    double ActorFloatVirtual(std::uint32_t,std::uint32_t,std::uint32_t) override{Unbound();}
    void ActorVoidVirtual(std::uint32_t,std::uint32_t) override{Unbound();}
    void SetValidatedProperty(std::uint32_t,std::uint32_t,std::int32_t) override{Unbound();}
    void UpdateHealthStatus(std::uint32_t) override{Unbound();}
};
}
CombatDeathStateReset::CombatDeathStateReset(CombatActorRegistry& registry,CombatSkillExecution& skills,
    CombatSkillSystemOwner& skill_system,CombatMonsterStateEvents& events,std::function<void(std::uint32_t,float)> alpha_reset)
    :registry_(registry),skills_(skills),events_(events),alpha_reset_(std::move(alpha_reset)){
    if(!skills.Uses(registry,skill_system))throw std::invalid_argument("Combat reset requires its actor and SkillSystem owners");
}
void CombatDeathStateReset::Validate(std::uint32_t actor){
    auto lease=registry_.Retain(actor);
    const auto player=registry_.Kind(actor)==CombatActorKind::player;
    (void)skills_.Property(actor).PropertyRoot();
    const auto attached=player?registry_.Player(actor).HasModelChild():registry_.Monster(actor).HasModelChild();
    if(attached && !alpha_reset_)throw std::logic_error("Combat death attached model alpha reset is not bound");
}
void CombatDeathStateReset::Reset(std::uint32_t actor){
    Validate(actor);
    auto lease=registry_.Retain(actor);
    const auto player=registry_.Kind(actor)==CombatActorKind::player;
    auto& chain=skills_.Property(actor);
    ResetRuntime runtime(chain,registry_,actor,player,skills_,events_,alpha_reset_);
    (void)ScriptSkillCollection::ResetObjectProperties(kActor,runtime);
}
void CombatDeathStateReset::ResetTurnProperty(std::uint32_t actor){
    SetTurnProperty(actor,0u);
}
void CombatDeathStateReset::SetTurnProperty(std::uint32_t actor,std::uint32_t value){
    if(value>2u)throw std::invalid_argument("Combat turn property value");
    auto lease=registry_.Retain(actor);
    const auto player=registry_.Kind(actor)==CombatActorKind::player;
    auto& chain=skills_.Property(actor);
    ResetRuntime runtime(chain,registry_,actor,player,skills_,events_,alpha_reset_,value);
    (void)runtime.InvokeVirtual(kActor,196u,std::array<std::uint32_t,1>{value});
}
}
