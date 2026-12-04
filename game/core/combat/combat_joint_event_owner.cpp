#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/objects/object_memory.h"
#include "core/scripting/native_script_event_router.h"
#include <map>
#include <stdexcept>
#include <string_view>

namespace pal4::portable {
struct CombatJointEventOwner::Impl {
    ObjectMemory& memory;CombatActorRegistry& registry;NativeScriptEventRouter& router;
    std::map<std::uint32_t,CombatJointEventPair> records;
    std::map<std::uint32_t,std::uint32_t> actor_records;
    Impl(ObjectMemory& m,CombatActorRegistry& a,NativeScriptEventRouter& r):memory(m),registry(a),router(r){static const int domain{};router.ClaimTypedPayloadOwner(this,&domain);}
    ~Impl(){if(!records.empty() || !actor_records.empty())std::terminate();router.ReleaseTypedPayloadOwner(this);}
    std::uint32_t Address(std::uint32_t actor)const{if(!actor || actor>0x7ffffu || !registry.Contains(actor))throw std::invalid_argument("Combat joint actor identity");return 0x80000000u+actor*0x1000u;}
    std::uint32_t Emit(std::string_view event,std::uint32_t actor,std::uint32_t target){
        const auto address=Address(actor),other=Address(target);auto first=registry.Retain(actor),second=registry.Retain(target);
        const auto token=memory.Allocate(8u);struct Retire{Impl& p;std::uint32_t token;~Retire(){p.records.erase(token);(void)p.memory.Free(token);}} retire{*this,token};
        memory.WriteDword(token,address+716u);memory.WriteDword(token+4u,other);records.emplace(token,CombatJointEventPair{actor,target});
        return router.DispatchTyped(event,token,this);
    }
    std::uint32_t EmitActor(std::uint32_t actor,std::string_view event){
        const auto address=Address(actor);auto lease=registry.Retain(actor);const auto token=memory.Allocate(4u);
        struct Retire{Impl& p;std::uint32_t token;~Retire(){p.actor_records.erase(token);(void)p.memory.Free(token);}} retire{*this,token};
        memory.WriteDword(token,address+716u);actor_records.emplace(token,actor);
        return router.DispatchTyped(event,token,this);
    }
};
CombatJointEventOwner::CombatJointEventOwner(ObjectMemory& m,CombatActorRegistry& a,NativeScriptEventRouter& r):impl_(std::make_unique<Impl>(m,a,r)){}
CombatJointEventOwner::~CombatJointEventOwner()=default;
std::uint32_t CombatJointEventOwner::EmitJointRespond(std::uint32_t actor,std::uint32_t target){return impl_->Emit("joint_attack_respond",actor,target);}
std::uint32_t CombatJointEventOwner::EmitSelectJoin(std::uint32_t actor,std::uint32_t target){return impl_->Emit("select_join_atk",actor,target);}
std::uint32_t CombatJointEventOwner::EmitUiSelect(std::uint32_t actor,bool selected){return impl_->EmitActor(actor,selected?"ae_ui_select":"ae_ui_unselect");}
std::uint32_t CombatJointEventOwner::EmitUiControl(std::uint32_t actor){if(impl_->registry.Kind(actor)!=CombatActorKind::player)throw std::invalid_argument("Combat UI control requires a Player");return impl_->EmitActor(actor,"re_start_ui_control");}
std::uint32_t CombatJointEventOwner::EmitCanTakeAction(std::uint32_t actor){if(impl_->registry.Kind(actor)!=CombatActorKind::player)throw std::invalid_argument("Combat ready event requires a Player");return impl_->EmitActor(actor,"re_can_take_action");}
std::uint32_t CombatJointEventOwner::EmitMonsterCanTakeAction(std::uint32_t actor){if(impl_->registry.Kind(actor)!=CombatActorKind::monster)throw std::invalid_argument("Combat ready event requires a Monster");return impl_->EmitActor(actor,"me_can_take_action");}
std::uint32_t CombatJointEventOwner::EmitActionProgress(std::uint32_t actor){return impl_->EmitActor(actor,impl_->registry.Kind(actor)==CombatActorKind::player?"re_moved_at_action_sequence":"me_moved_at_action_sequence");}
bool CombatJointEventOwner::Owns(std::uint32_t token)const noexcept{return impl_->router.CurrentTypedPayloadOwner()==impl_.get() && impl_->records.contains(token);}
CombatJointEventPair CombatJointEventOwner::Decode(std::uint32_t token)const{if(!Owns(token))throw std::out_of_range("expired or foreign Combat joint event");return impl_->records.at(token);}
bool CombatJointEventOwner::OwnsActor(std::uint32_t token)const noexcept{return impl_->router.CurrentTypedPayloadOwner()==impl_.get() && impl_->actor_records.contains(token);}
std::uint32_t CombatJointEventOwner::DecodeActor(std::uint32_t token)const{if(!OwnsActor(token))throw std::out_of_range("expired or foreign Combat selection event");return impl_->actor_records.at(token);}
bool CombatJointEventOwner::Uses(const ObjectMemory& memory,const CombatActorRegistry& registry,const NativeScriptEventRouter& router)const noexcept{return &impl_->memory==&memory && &impl_->registry==&registry && &impl_->router==&router;}
}
