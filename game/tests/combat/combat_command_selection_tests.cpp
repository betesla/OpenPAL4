#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/objects/object_memory.h"
#include "core/scripting/native_script_event_router.h"
#include <stdexcept>
#include <string>
#include <iostream>
#include <source_location>
using namespace pal4::portable;
namespace {
void Check(bool v,std::source_location where=std::source_location::current()){
    if(!v)throw std::runtime_error("Combat command assertion at line "+std::to_string(where.line()));
}
struct Selection final:ICombatAttackSelection {
    std::uint32_t mode{},target{};
    std::uint32_t AttackMode(std::uint32_t) override{return mode;}
    std::optional<std::uint32_t> FirstOpposingActor(std::uint32_t) override{return target?std::optional{target}:std::nullopt;}
};
}
int main() try {
    OriginalCombatData data;OriginalCombatRecord model;
    model.fields["MA_MODEL"]=std::string("fixture");model.fields["MA_TEXTURE"]=std::string();
    for(int i=1;i<=5;++i)model.fields["MONSTER_MAGIC_"+std::to_string(i)]=std::uint32_t{};
    data.monsters.emplace(1,model);data.monsters.emplace(2,model);
    CombatMonsterModel a(data,1,0),b(data,2,1);CombatActorRegistry actors;
    const auto actor=actors.Register(a),target=actors.Register(b);
    ObjectMemory memory;pal4::NativeScriptEventRouter router;Selection service;service.target=target;
    int existing{};router.ClaimTypedPayloadOwner(&existing);
    {
        CombatCommandSelection commands(memory,actors,router,service);
        std::uint32_t expired{};unsigned manual{},automatic{},closed{};bool fail{},nested{};
        auto close=router.Subscribe(router.Key("re_close_ui_control"),3,[&](auto){++closed;});
        auto start=router.Subscribe(router.Key("start_select_target"),3,[&](auto record){
            Check(commands.OwnsCurrentPayload(record));Check(commands.ReadWord(record,0)==actor+716);
            Check(commands.ReadWord(record,4)==0 && commands.ReadWord(record,12)==4);expired=record;++manual;
            if(nested){nested=false;service.mode=1;commands.DispatchAttack(actor);service.mode=0;
                Check(commands.OwnsCurrentPayload(record) && commands.ReadWord(record,12)==4);}
            if(fail)throw std::runtime_error("expected");
        });
        auto selected=router.Subscribe(router.Key("re_select_command_target"),3,[&](auto record){
            Check(commands.OwnsCurrentPayload(record));Check(commands.ReadWord(record,4)==target);
            Check(actors.BorrowCount(actor)>0 && actors.BorrowCount(target)>0);++automatic;
        });
        commands.DispatchAttack(actor);Check(manual==1 && closed==1 && memory.AllocationCount()==0);
        bool rejected=false;try{(void)commands.ReadWord(expired,0);}catch(const std::out_of_range&){rejected=true;}Check(rejected);
        service.mode=1;commands.DispatchAttack(actor);Check(automatic==1 && closed==2);
        service.target=0;commands.DispatchAttack(actor);Check(automatic==1 && closed==3);
        service.mode=0;fail=true;rejected=false;
        try{commands.DispatchAttack(actor);}catch(const std::runtime_error&){rejected=true;}
        Check(rejected && memory.AllocationCount()==0 && actors.BorrowCount(actor)==0 && !router.CurrentTypedPayloadOwner());
        fail=false;service.target=target;nested=true;commands.DispatchAttack(actor);
        Check(manual==3 && automatic==2 && memory.AllocationCount()==0 && actors.BorrowCount(actor)==0);
        (void)router.Unsubscribe(close);(void)router.Unsubscribe(start);(void)router.Unsubscribe(selected);
        unsigned magic_manual{},magic_group{},magic_close{};
        commands.BindMagic([](auto id){return id==5000u || id==5701u;},[](auto id){return id==5000u?2u:4u;},[](auto){return 0u;});
        close=router.Subscribe(router.Key("re_close_ui_control"),3,[&](auto){++magic_close;});
        start=router.Subscribe(router.Key("start_select_target"),3,[&](auto record){Check(commands.ReadWord(record,0)==actor+716u && commands.ReadWord(record,4)==0u && commands.ReadWord(record,8)==5000u && commands.ReadWord(record,12)==0u);++magic_manual;});
        selected=router.Subscribe(router.Key("re_select_command_target"),3,[&](auto record){Check(commands.ReadWord(record,4)==target && commands.ReadWord(record,8)==5701u && commands.ReadWord(record,12)==0u);++magic_group;});
        commands.DispatchMagic(actor,5000u);
        commands.DispatchMagic(actor,5701u);
        // Invalid resources are rejected before actor retention or event dispatch.
        Check(!commands.CanUseResource(pal4::CombatActionKind::Magic,actor,9999u));
        bool unavailable=false;
        try {commands.DispatchMagic(actor,9999u);}
        catch(const std::invalid_argument&){unavailable=true;}
        Check(unavailable && actors.BorrowCount(actor)==0 && actors.BorrowCount(target)==0);
        Check(magic_manual==1u && magic_group==1u && magic_close==2u && memory.AllocationCount()==0u);
        for(auto kind:{pal4::CombatActionKind::Magic,pal4::CombatActionKind::Stunt}){
            if(kind==pal4::CombatActionKind::Stunt)
                commands.BindResourceCommand(kind,[](auto id){return id==5000u;},[](auto){return 2u;},[](auto){return 0u;});
            unsigned previews{};
            Check(!commands.PreviewResource(kind,actor,5000u));
            commands.BindResourcePreview(kind,[&](auto who,auto id)->std::optional<CombatSkillQuote>{
                Check(who==actor && id==5000u);++previews;return CombatSkillQuote{7,false};
            });
            const auto offer=commands.PreviewResource(kind,actor,5000u);
            Check(offer && !offer->allowed && offer->cost==7 && previews==1);
            Check(!commands.PreviewResource(kind,actor,9999u) && previews==1);
            commands.UnbindResourceCommand(kind);
            Check(!commands.PreviewResource(kind,actor,5000u) && previews==1);
        }
        (void)router.Unsubscribe(close);(void)router.Unsubscribe(start);(void)router.Unsubscribe(selected);
    }
    router.ReleaseTypedPayloadOwner(&existing);actors.Unregister(actor);actors.Unregister(target);
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
