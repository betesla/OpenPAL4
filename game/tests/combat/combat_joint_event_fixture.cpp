#include "core/combat/combat_joint_event_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/objects/object_memory.h"
#include "core/scripting/native_script_event_router.h"
#include <stdexcept>

namespace pal4::portable {
void TestCombatJointEventOwner(ObjectMemory& memory,CombatActorRegistry& actors,
                               NativeScriptEventRouter& router,std::uint32_t source,std::uint32_t target){
    CombatJointEventOwner events(memory,actors,router);std::uint32_t expired{};unsigned calls{};
    const auto source_count=actors.BorrowCount(source),target_count=actors.BorrowCount(target);
    const auto subscription=router.Subscribe(router.Key("joint_attack_respond"),2,[&](std::uint32_t token){
        const auto pair=events.Decode(token);
        if(!events.Owns(token) || pair.actor!=source || pair.target!=target ||
           memory.ReadDword(token)!=0x80000000u+source*0x1000u+716u ||
           memory.ReadDword(token+4u)!=0x80000000u+target*0x1000u ||
           actors.BorrowCount(source)<=source_count || actors.BorrowCount(target)<=target_count)
            throw std::logic_error("Combat joint event payload or lease");
        expired=token;++calls;
    });
    try{(void)events.EmitJointRespond(source,target);}catch(...){(void)router.Unsubscribe(subscription);throw;}
    if(!router.Unsubscribe(subscription) || calls!=1u || events.Owns(expired) ||
       actors.BorrowCount(source)!=source_count || actors.BorrowCount(target)!=target_count)
        throw std::logic_error("Combat joint event retirement");
    bool rejected=false;try{(void)events.Decode(expired);}catch(const std::out_of_range&){rejected=true;}
    if(!rejected)throw std::logic_error("Combat joint event retained expired payload");
    const auto select=router.Subscribe(router.Key("ae_ui_select"),2,[&](std::uint32_t token){
        if(!events.OwnsActor(token) || events.Owns(token) || events.DecodeActor(token)!=source ||
           memory.ReadDword(token)!=0x80000000u+source*0x1000u+716u || actors.BorrowCount(source)<=source_count)
            throw std::logic_error("Combat selection event payload or lease");
        expired=token;
    });
    try{(void)events.EmitUiSelect(source,true);}catch(...){(void)router.Unsubscribe(select);throw;}
    if(!router.Unsubscribe(select) || events.OwnsActor(expired) || actors.BorrowCount(source)!=source_count)
        throw std::logic_error("Combat selection event retirement");
}
}
