#pragma once
#include "core/combat/native_combat_actor_skill_runtime.h"
#include "core/combat/native_combat_status_property_chain.h"
#include "core/objects/native_base_object_memory.h"
#include "core/combat/native_skill_system_owner.h"
#include "core/characters/native_player_combat_events.h"
#include "core/combat/native_combat_player_actor_owner.h"
#include "core/combat/native_combat_skill_actor_registry.h"
#include "core/combat/native_skill_record_catalog.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/native_combat_actor_skill_events.h"
#include "native_combat_parameter_skill_probe.h"
#include <array>
#include <bit>
#include <iostream>
#include <stdexcept>

namespace pal4::test {
// Exercise real event40 callbacks and actor-owned links, for both concrete
// Combat Player and Monster owners. No raw status/ownership writes are used.
template<class Owner>
void VerifyNativeCombatStatusChain(Owner& owner,NativeCombatActorSkillRuntime& skills,
    INativeSkillSystemServices& system,NativeScriptEventRouter& router,NativeSkillRecordCatalog& catalog) {
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto word=[](std::uint32_t a){return *reinterpret_cast<const std::uint32_t*>(a);};
    const auto a=owner.Address(),base=word(a+800u);
    const auto allocations=owner.OwnedAllocations();
    const auto hp=skills.CurrentStat(7u);
    const auto attack=skills.AllowsAttack(),damage=skills.AllowsDamage();
    const auto command=skills.CommandAvailability(0u);
    std::array<bool,5> original_commands{};
    for(unsigned mode=0;mode<original_commands.size();++mode)
        original_commands[mode]=skills.CommandAvailability(mode);
    const auto event=system.PropertyEvents().Lookup(40u);
    check(word(a+636u)==0u && skills.AllowsAction(),"status fixture starts with unwrapped action availability");
    const auto set=[&](float value){skills.SetCombatEvent(event,std::bit_cast<std::uint32_t>(value));};
    // ae_end_action synchronously expires an active status, replacing actor+800
    // before the original lifecycle forwards to its current property owner.
    set(1.f);
    unsigned end_calls{};
    const auto subscription=router.Subscribe(router.Key("ae_end_action"),1u,[&](std::uint32_t payload){
        if(word(payload)!=a+716u)return;
        ++end_calls;set(0.f);
    });
    try{skills.EndAction([](std::uint32_t,std::uint32_t){});}catch(...){(void)router.Unsubscribe(subscription);throw;}
    (void)router.Unsubscribe(subscription);
    check(end_calls==1u && word(a+800u)==base && owner.OwnedAllocations()==allocations,
          "end action forwards to the live property after synchronous status expiry");
    // A synchronous event must not make an arbitrary foreign node a valid owner.
    const auto foreign_subscription=router.Subscribe(router.Key("ae_end_action"),1u,[&](std::uint32_t payload){
        if(word(payload)==a+716u)*reinterpret_cast<std::uint32_t*>(a+800u)=0x1234u;
    });
    bool foreign_rejected{};
    try{skills.EndAction([](std::uint32_t,std::uint32_t){});}catch(const std::exception&){foreign_rejected=true;}
    *reinterpret_cast<std::uint32_t*>(a+800u)=base;
    (void)router.Unsubscribe(foreign_subscription);
    check(foreign_rejected,"end action rejects a foreign property owner after notification");
    set(1.f);
    auto root=word(a+800u);
    check(word(a+636u)==1u && word(root)==0x847730u && word(root+8u)==base &&
          *reinterpret_cast<const unsigned char*>(root+4u)==1u &&
          *reinterpret_cast<const unsigned char*>(a+796u)==1u,
          "event40 installs owned EAST_B1 wrapper over original base");
    check(owner.OwnedAllocations()==allocations+1u && !skills.AllowsAction(),
          "EAST_B1 allocates one node and blocks action");
    skills.SetCombatEvent(system.PropertyEvents().Lookup(41u),std::bit_cast<std::uint32_t>(0.f));
    check(word(a+640u)==0u && word(a+800u)==root &&
          owner.OwnedAllocations()==allocations+1u && !skills.AllowsAction(),
          "EAST_C clear preserves the independent EAST_B owned chain");
    constexpr std::array extract_events{20u,28u,29u,30u,31u,32u};
    for(unsigned index=0;index<extract_events.size();++index) {
        const auto original=word(a+440u+index*4u);
        const auto value=0.125f*static_cast<float>(index+1u);
        skills.SetCombatEvent(system.PropertyEvents().Lookup(extract_events[index]),std::bit_cast<std::uint32_t>(value));
        check(word(a+440u+index*4u)==std::bit_cast<std::uint32_t>(value) &&
              word(a+800u)==root && owner.OwnedAllocations()==allocations+1u && skills.CurrentStat(7u)==hp,
              "all six extract callbacks traverse the owned status chain without changing HP or ownership");
        skills.SetCombatEvent(system.PropertyEvents().Lookup(extract_events[index]),original);
        check(word(a+440u+index*4u)==original,"extract float restoration is exact");
    }
    check(skills.CurrentStat(7u)==hp && skills.AllowsAttack()==attack &&
          skills.AllowsDamage()==damage && skills.CommandAvailability(0u)==command,
          "wrapped numeric and inherited predicates preserve original behavior");
    skills.Defend();skills.NotifyPhysicalAttack(a);skills.NotifyCriticalAttack(a);
    NativeCombatActorSkillEvents notifications(owner,router,catalog);
    for(const auto slot:{308u,312u,316u,320u})
        notifications.InvokeVirtual(a,slot,std::array{a,catalog.Address(7648u),1u});
    check(word(a+800u)==root && !skills.AllowsAction(),"lifecycle/attack forwarding preserves active status");
    set(1.f);
    root=word(a+800u);
    check(word(root)==0x847730u && word(root+8u)==base && owner.OwnedAllocations()==allocations+1u,
          "reapplication deduplicates status without leaking retired wrapper");
    set(0.f);
    check(word(a+636u)==0u && word(a+800u)==base && owner.OwnedAllocations()==allocations && skills.AllowsAction(),
          "clearing event40 restores original base ownership and action availability");
    set(0.f);
    check(word(a+800u)==base && owner.OwnedAllocations()==allocations,"repeated clear is balanced");
    set(4.f);
    root=word(a+800u);
    check(word(a+636u)==4u && word(root)==0x847310u && word(root+8u)==base &&
          owner.OwnedAllocations()==allocations+1u && !skills.AllowsAction(),
          "event40 variant4 installs its original owned action-blocking wrapper");
    check(skills.CurrentStat(7u)==hp && skills.AllowsAttack()==attack &&
          skills.AllowsDamage()==damage && skills.CommandAvailability(0u)==command,
          "variant4 preserves inherited predicates and numeric access");
    for(const auto slot:{308u,312u,316u,320u})
        notifications.InvokeVirtual(a,slot,std::array{a,catalog.Address(7315u),1u});
    set(1.f);
    check(word(word(a+800u))==0x847730u && word(word(a+800u)+8u)==base &&
          owner.OwnedAllocations()==allocations+1u,"variant1 replaces variant4 by original property ID1");
    set(4.f);set(4.f);
    check(word(word(a+800u))==0x847310u && word(word(a+800u)+8u)==base &&
          owner.OwnedAllocations()==allocations+1u,"variant4 replacement and reapplication retain one owned wrapper");
    set(0.f);
    check(word(a+800u)==base && owner.OwnedAllocations()==allocations && skills.AllowsAction(),
          "variant4 clear restores exact base ownership and action availability");
    {
        NativeBaseObjectMemory memory;const std::uint32_t base_table=0x846130u;
        NativeCombatStatusPropertyChain chain(memory,base_table);
        const auto terminal=memory.Allocate(12u);
        memory.WriteDword(terminal,base_table);memory.WriteByte(terminal+4u,0u);memory.WriteDword(terminal+8u,0u);
        check(!chain.ActorCountOverride(terminal),"base actor count remains inherited");
        const auto five=chain.Create(1u,5u);chain.AttachPrevious(five.property,{true,terminal});
        check(chain.ActorCountOverride(five.property)==98u,"original EAST_B5 slot112 returns 98");
        chain.Destroy(five.property);
        const auto terminal6=memory.Allocate(12u);
        memory.WriteDword(terminal6,base_table);memory.WriteByte(terminal6+4u,0u);memory.WriteDword(terminal6+8u,0u);
        const auto six=chain.Create(1u,6u);chain.AttachPrevious(six.property,{true,terminal6});
        check(chain.ActorCountOverride(six.property)==99u,"original EAST_B6 slot112 returns 99");
        chain.Destroy(six.property);
    }
    {
        NativeBaseObjectMemory memory;const std::uint32_t base_table=0x846130u;
        NativeCombatStatusPropertyChain chain(memory,base_table);
        const auto terminal=memory.Allocate(12u);
        memory.WriteDword(terminal,base_table);memory.WriteByte(terminal+4u,0u);memory.WriteDword(terminal+8u,0u);
        const auto reactive=chain.Create(2u,5u);chain.AttachPrevious(reactive.property,{true,terminal});
        check(memory.ReadDword(reactive.property)==0x8466b0u && chain.CallValue(reactive.property,16u,0)==2,
              "EAST_C5 uses original vtable and property ID2");
        std::int32_t actual=100;unsigned reads=0;
        const auto current=[&](std::uint32_t i){check(i==7u,"reactive current index");++reads;return actual;};
        const auto apply=[&](std::uint32_t,std::int32_t v){actual=v;return v;};
        check(chain.SetExtended(reactive.property,a,7u,60,current,apply)==60 && reads==0,
              "unarmed EAST_C5 forwards HP unchanged");
        (void)chain.ForwardNotification(reactive.property,104u,std::array{a,0u,0u,9116u});
        check(chain.SetExtended(reactive.property,a,7u,40,current,apply)==80 && reads==2,
              "armed EAST_C5 reflects HP decrease through original setter");
        (void)chain.ForwardNotification(reactive.property,108u,std::array{a,0u,0u,0u});
        check(chain.SetExtended(reactive.property,a,7u,50,current,apply)==50,
              "EAST_C5 end notification clears reactive flag");
        chain.Destroy(reactive.property);
        check(memory.OutstandingAllocations()==0u,"EAST_C5 releases owned chain");
    }
    skills.SetCombatEvent(system.PropertyEvents().Lookup(41u),std::bit_cast<std::uint32_t>(5.f));
    root=word(a+800u);
    check(word(a+640u)==5u && word(root)==0x8466b0u && word(root+8u)==base &&
          owner.OwnedAllocations()==allocations+1u,"event41 installs owned EAST_C5 on real actor");
    check(skills.SetCurrentStatViaActor(7u,hp)==hp,"real actor forwards unarmed EAST_C5 setter");
    if(hp>4) {
        const auto middle=hp/2;
        (void)skills.SetCurrentStat(7u,middle);
        notifications.InvokeVirtual(a,316u,std::array{a,0u,9116u});
        (void)skills.SetCurrentStatViaActor(7u,middle-1);
        check(skills.CurrentStat(7u)==middle+1,"real actor slot104 arms EAST_C5 and reflects damage");
        notifications.InvokeVirtual(a,320u,std::array{a,0u,0u});
        (void)skills.SetCurrentStatViaActor(7u,middle);
        check(skills.CurrentStat(7u)==middle,"real actor slot108 clears EAST_C5 flag");
        (void)skills.SetCurrentStat(7u,hp);
    }
    skills.SetCombatEvent(system.PropertyEvents().Lookup(41u),std::bit_cast<std::uint32_t>(0.f));
    check(word(a+640u)==0u && word(a+800u)==base && owner.OwnedAllocations()==allocations,
          "event41 clears EAST_C5 and preserves owned base");
    const auto set_c=[&](float value){skills.SetCombatEvent(system.PropertyEvents().Lookup(41u),std::bit_cast<std::uint32_t>(value));};
    set_c(3.f);
    root=word(a+800u);
    check(word(a+640u)==3u && word(root)==NativeCombatStatusPropertyChain::kEastCThreeVtable &&
          word(root+8u)==base && word(root+12u)==0u && owner.OwnedAllocations()==allocations+1u,
          "event41 installs the original unarmed EAST_C3 wrapper");
    check(hp>2,"EAST_C3 HP gate probe requires a living actor with at least 3 HP");
    check(skills.SetCurrentStatViaActor(7u,hp-1)==hp-1,"unarmed EAST_C3 forwards HP writes");
    set(2.f);
    unsigned immune_calls{};
    const auto immunity=router.Subscribe(router.Key("ae_immunity_normal"),1u,[&](std::uint32_t payload){
        check(word(payload)==a+716u && word(root+12u)==0u,"EAST_C3 publishes immunity before arming");
        ++immune_calls;
    });
    try{skills.NotifyReceivedMagic(a);}catch(...){(void)router.Unsubscribe(immunity);throw;}
    (void)router.Unsubscribe(immunity);
    check(immune_calls==1u && word(root+12u)==a,"received Magic arms EAST_C3 below an outer EAST_B");
    (void)skills.SetCurrentStatViaActor(9u,skills.CurrentStat(9u));
    check(word(root+12u)==a,"EAST_C3 retains its pending gate across non-HP writes");
    check(skills.SetCurrentStatViaActor(7u,hp-2)==0 && skills.CurrentStat(7u)==hp-1 && word(root+12u)==0u,
          "armed EAST_C3 consumes exactly one HP write without changing the recipient's HP");
    check(skills.SetCurrentStatViaActor(7u,hp-2)==hp-2,"EAST_C3 forwards subsequent HP writes");
    (void)skills.SetCurrentStatViaActor(7u,hp);
    set_c(0.f);set(0.f);
    check(word(a+800u)==base && owner.OwnedAllocations()==allocations,"EAST_C3 clears with balanced ownership");
    set_c(4.f);
    root=word(a+800u);
    check(word(a+640u)==4u && word(root)==NativeCombatStatusPropertyChain::kEastCFourVtable &&
          word(root+8u)==base && owner.OwnedAllocations()==allocations+1u,
          "event41 installs the original owned EAST_C4 node");
    for(unsigned mode=0;mode<original_commands.size();++mode)
        check(!skills.AllowsDamage(mode) && skills.CommandAvailability(mode)==original_commands[mode],
              "top-level EAST_C4 denies recipients without changing commands");
    check(skills.AllowsAction() && skills.CurrentStat(7u)==hp,"EAST_C4 retains action and HP");
    set(2.f);
    check(word(word(a+800u)+8u)==root && !skills.AllowsDamage(0u) && !skills.AllowsDamage(4u) &&
          !skills.CommandAvailability(3u),"an outer EAST_B still forwards recipient checks to EAST_C4");
    set_c(5.f);
    check(word(word(a+800u))==NativeCombatStatusPropertyChain::kEastCFiveVtable &&
          owner.OwnedAllocations()==allocations+2u && skills.AllowsDamage()==damage &&
          !skills.CommandAvailability(3u),"EAST_C5 replaces EAST_C4 by property ID2 and preserves EAST_B");
    set_c(0.f);
    check(word(a+640u)==0u && word(word(a+800u))==NativeCombatStatusPropertyChain::kEastBTwoVtable &&
          owner.OwnedAllocations()==allocations+1u && skills.AllowsDamage()==damage,
          "clearing EAST_C restores recipient checks and retains independent EAST_B");
    set(0.f);
    check(word(a+800u)==base && owner.OwnedAllocations()==allocations,
          "clearing both status groups restores the exact original base chain");
    set(5.f);root=word(a+800u);
    check(word(a+636u)==5u && word(root)==0x8471b0u && word(root+8u)==base &&
          owner.OwnedAllocations()==allocations+1u && skills.AllowsAction(),
          "EAST_B5 retains the original owned terminal and forwards action availability");
    for(unsigned mode=0;mode<original_commands.size();++mode)
        check(skills.CommandAvailability(mode)==original_commands[mode],
              "EAST_B5 forwards all command kinds");
    check(skills.AllowsAttack()==attack && skills.AllowsDamage()==damage,
          "EAST_B5 retains inherited attack and damage predicates");
    set(5.f);check(word(word(a+800u))==0x8471b0u && owner.OwnedAllocations()==allocations+1u,
          "EAST_B5 reapplication retains exactly one owned wrapper");
    set(0.f);check(word(a+800u)==base && owner.OwnedAllocations()==allocations,
          "EAST_B5 removal restores the original terminal");
    std::cout<<"Native Combat EAST_B5: original vtable, forwarded predicates and owned cleanup pass\n";
    set(5.f);set(6.f);root=word(a+800u);
    check(word(a+636u)==6u && word(root)==0x847050u && word(root+8u)==base &&
          owner.OwnedAllocations()==allocations+1u && skills.AllowsAction(),
          "EAST_B6 retains the owned terminal and forwards action availability");
    for(unsigned mode=0;mode<original_commands.size();++mode)
        check(skills.CommandAvailability(mode)==original_commands[mode],"EAST_B6 forwards command predicates");
    check(skills.AllowsAttack()==attack && skills.AllowsDamage()==damage,"EAST_B6 forwards attack and damage predicates");
    set(6.f);check(word(word(a+800u))==0x847050u && owner.OwnedAllocations()==allocations+1u,
          "EAST_B6 reapplication retains one wrapper");
    set(0.f);check(word(a+800u)==base && owner.OwnedAllocations()==allocations,"EAST_B6 removal restores terminal ownership");
    std::cout<<"Native Combat EAST_B6: original vtable, slot112=99, forwarding and owned cleanup pass\n";
    set(2.f);root=word(a+800u);
    check(word(a+636u)==2u && word(root)==0x8475d0u && word(root+8u)==base &&
          owner.OwnedAllocations()==allocations+1u && skills.AllowsAction(),
          "EAST_B2 retains original owned terminal and general action availability");
    check(!skills.CommandAvailability(3u) && !skills.CommandAvailability(4u) &&
          skills.CommandAvailability(0u)==command && skills.AllowsAttack()==attack && skills.AllowsDamage()==damage,
          "EAST_B2 only blocks command kinds3/4 and forwards inherited predicates");
    set(0.f);check(word(a+800u)==base && owner.OwnedAllocations()==allocations && skills.AllowsAction(),
          "EAST_B2 clear restores terminal and owned allocation count");
    std::cout<<"Native Combat EAST_B2: original vtable, shared56D9B0 command3/4 gate, inherited actions and owned cleanup pass\n";
    set(3.f);root=word(a+800u);
    check(word(a+636u)==3u && word(root)==0x847470u && word(root+8u)==base &&
          owner.OwnedAllocations()==allocations+1u && skills.AllowsAction(),
          "EAST_B3 retains original owned terminal and general action availability");
    for(unsigned mode=0;mode<original_commands.size();++mode)
        check(skills.CommandAvailability(mode)==((mode==2u || mode==4u)?false:original_commands[mode]),
              "EAST_B3 blocks command kinds2/4 and forwards the other modes");
    check(skills.AllowsAttack()==attack && skills.AllowsDamage()==damage,
          "EAST_B3 retains inherited attack and damage predicates");
    set(2.f);set(3.f);set(3.f);
    check(word(word(a+800u))==0x847470u && word(word(a+800u)+8u)==base &&
          owner.OwnedAllocations()==allocations+1u,
          "EAST_B3 replacement and reapplication retain one owned wrapper");
    set(0.f);
    check(word(a+800u)==base && owner.OwnedAllocations()==allocations && skills.AllowsAction(),
          "EAST_B3 clear restores terminal ownership and action availability");
    std::cout<<"Native Combat EAST_B3: original vtable, shared56D9E0 command2/4 gate, replacement and owned cleanup pass\n";
    std::cout<<"Native Combat EAST_B1: event40, owned wrapper, action blocking, inherited dispatch, reapply and clear pass\n";
    std::cout<<"Native Combat EAST_B4: event40, original vtable, notification forwarding, cross-variant deduplication and clear pass\n";
}
template<class Owner>
void VerifyOriginalTimedCombatStatus(Owner& owner,NativeCombatActorSkillRuntime& skills,
    const NativeSkillRecordCatalog& catalog) {
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto word=[](std::uint32_t a){return *reinterpret_cast<const std::uint32_t*>(a);};
    const auto a=owner.Address();
    const auto count=[&]{unsigned found{};for(auto p=word(a+680u);p!=word(a+684u);p+=12u)if(word(p))++found;return found;};
    check(count()==0u && skills.AllowsAction(),"original7648 fixture starts without timed status");
    check(skills.AddRecord(7648u,a) && count()==1u && word(a+636u)==1u && !skills.AllowsAction(),
          "original7648 addition executes real9100 and wrapped skill notifications");
    check(skills.AddRecord(7648u,a) && count()==1u && word(a+636u)==1u && !skills.AllowsAction(),
          "original7648 mutex40 replacement retains exactly one live status");
    skills.Advance(2u);
    check(count()==1u && word(a+636u)==1u && !skills.AllowsAction(),"original7648 remains active before three-turn limit");
    skills.Advance(1u);
    check(count()==0u && word(a+636u)==0u && skills.AllowsAction(),
          "original7648 expiry removes status through real notifications and stat rebuild");
    skills.Advance(0u);
    check(word(a+680u)==word(a+684u),"expired7648 list compacts without a live entry");
    std::cout<<"Native Combat original7648: real9100, four notification slots, mutex replacement, three-turn expiry and restored action pass\n";
    const auto record=catalog.Address(7315u);
    check(record!=0u,"original7315 resource is present");
    const auto duration=word(record+12u);
    check(duration>0u && duration<100u,"original7315 has a bounded natural turn duration");
    check(skills.AddRecord(7315u,a) && count()==1u && word(a+636u)==4u && !skills.AllowsAction(),
          "original7315 applies real EAST_B4 through skill callbacks");
    skills.Advance(duration-1u);
    check(count()==1u && word(a+636u)==4u && !skills.AllowsAction(),
          "original7315 remains active until its resource turn limit");
    skills.Advance(1u);
    check(count()==0u && word(a+636u)==0u && skills.AllowsAction(),
          "original7315 expires through real removal notifications and stat rebuild");
    std::cout<<"Native Combat original7315: EAST_B4 actual resource duration="<<duration<<", blocked action and natural expiry pass\n";
    const auto ban=catalog.Address(7651u);
    check(ban!=0u,"original7651 resource is present");
    const auto ban_duration=word(ban+12u);
    check(ban_duration>0u && ban_duration<100u,"original7651 has a bounded natural turn duration");
    check(skills.AddRecord(7651u,a) && count()==1u && word(a+636u)==3u &&
          word(word(a+800u))==0x847470u && skills.AllowsAction() && !skills.CommandAvailability(2u),
          "original7651 applies real EAST_B3 through skill callbacks");
    skills.Advance(ban_duration-1u);
    check(count()==1u && word(a+636u)==3u,"original7651 remains active until its resource turn limit");
    skills.Advance(1u);
    check(count()==0u && word(a+636u)==0u && skills.AllowsAction(),
          "original7651 expires through real removal notifications and stat rebuild");
    std::cout<<"Native Combat original7651: EAST_B3 actual resource duration="<<ban_duration<<", blocked command and natural expiry pass\n";
    const auto confusion=catalog.Address(7652u);
    check(confusion!=0u,"original7652 resource is present");
    const auto confusion_duration=word(confusion+12u);
    check(confusion_duration>0u && confusion_duration<100u,"original7652 has a bounded natural turn duration");
    check(skills.AddRecord(7652u,a) && count()==1u && word(a+636u)==6u &&
          word(word(a+800u))==0x847050u && skills.AllowsAction(),
          "original7652 applies real EAST_B6 through skill callbacks");
    skills.Advance(confusion_duration-1u);
    check(count()==1u && word(a+636u)==6u,"original7652 remains active until its resource turn limit");
    skills.Advance(1u);
    check(count()==0u && word(a+636u)==0u && skills.AllowsAction(),"original7652 expires and restores the actor property");
    std::cout<<"Native Combat original7652: EAST_B6 actual resource duration="<<confusion_duration<<", natural expiry and cleanup pass\n";
}
inline void VerifyLoadedCombatPlayerPropertySkills(NativePlayerManagerSession& source,
    NativeInventorySession& inventory,const NativeGameDatabase& database,INativeSkillSystemServices& system) {
    NativeSkillRecordCatalog catalog(database);NativeScriptEventRouter router;
    NativeCombatSkillActorRegistry registry(router,catalog,system);
    for(unsigned index=0;index<4u;++index){
        NativeCombatPlayerActorOwner player;(void)player.Construct(source,index);
        NativeCombatActorSkillRuntime skills(player,registry,inventory);
        VerifyNativeCombatStatusChain(player,skills,system,router,catalog);
        VerifyOriginalTimedCombatStatus(player,skills,catalog);
        VerifyOriginalCombatHaste(player,skills,system,router,catalog);
        skills.SetCombatEvent(system.PropertyEvents().Lookup(40u),std::bit_cast<unsigned>(4.f));
        skills.Close();player.Destroy();
        if(player.OwnedAllocations())throw std::runtime_error("wrapped Player destruction leaks");
    }
    if(registry.Count())throw std::runtime_error("status probe retains registered Player");
    std::cout<<"Native Combat property skills: four actual loaded Players, EAST_B1/2/3/4, CA_SPEED/haste and wrapped destruction pass\n";
}
}
