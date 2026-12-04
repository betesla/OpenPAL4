#pragma once
#include "core/combat/native_combat_skill_domain.h"
#include "core/combat/native_combat_actor_skill_runtime.h"
#include "core/combat/native_combat_system_image.h"
#include "core/combat/native_magic_window_records.h"
#include "core/inventory/native_inventory_session.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_stunt_sequence_task.h"
#include "core/combat/combat_end_action_task.h"
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>

namespace pal4::test {
// Actual learned5507/stock/SP; only task-mode selection is a component fixture.
inline void VerifyNativeQuickStunt(NativeCombatSkillDomain& domain,
    NativeCombatActorSkillRuntime& source,NativeCombatActorSkillRuntime& target,
    NativeInventorySession& inventory,const NativeMagicWindowRecords& records,
    NativeCombatSystemImage& image,NativeScriptEventRouter& router,const std::filesystem::path& output){
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto word=[](unsigned a){return *reinterpret_cast<const unsigned*>(a);};
    const auto record=records.StuntAddress(5507u);
    check(record&&!image.Mode()&&image.State()>=2u&&image.State()<=5u&&!domain.Count(),"Quick Stunt starts with idle actual domain and original5507");
    bool learned{};for(auto id:source.LearnedPlayerStunts())if(id==5507u)learned=true;
    const auto sp=source.CurrentStat(8u),cost=static_cast<int>(word(record+116u));
    check(learned&&cost>0&&sp>=cost&&source.CanUsePlayerStunt(record,records),"Quick Stunt uses actual learned skill and sufficient real SP");
    std::map<unsigned,unsigned> before,picked;
    for(std::size_t n=0;n<inventory.PropertyRecordCount();++n){const auto id=word(inventory.PropertyRecordAt(n));before[id]=inventory.ItemCount(id);}
    const auto money=word(inventory.Address()+308u);
    const auto hp=target.CurrentStat(7u);
    unsigned failures{},money_picked{},successes{};
    std::array<unsigned,3> tokens{};
    struct Routes{NativeScriptEventRouter& router;std::array<unsigned,3>& tokens;~Routes(){for(auto t:tokens)if(t)(void)router.Unsubscribe(t);}} routes{router,tokens};
    tokens[0]=router.Subscribe(router.Key("add_picked_property"),3u,[&](unsigned p){picked[word(p)]+=word(p+4u);++successes;});
    tokens[1]=router.Subscribe(router.Key("add_picked_money"),3u,[&](unsigned p){money_picked+=word(p);++successes;});
    tokens[2]=router.Subscribe(router.Key("pick_up_fail"),3u,[&](unsigned){++failures;});
    const auto allocations=domain.OwnedAllocations(),texts=domain.OwnedTexts(),subscriptions=domain.Subscriptions(),casts=domain.Casts();
    struct Mode{NativeCombatSystemImage& image;~Mode(){image.Mode()=0u;}} mode{image};image.Mode()=1u;
    auto task=domain.Create(record,target.ActorAddress());
    check(task&&word(task)==QuickStuntSequenceTask::kVtable,"actual factory selects QuickStunt");
    domain.Cancel(task);
    check(!domain.Count()&&source.CurrentStat(8u)==sp&&target.CurrentStat(7u)==hp&&!failures&&!successes,"cold Quick Stunt cancel preserves SP and target");
    task=domain.Create(record,target.ActorAddress());unsigned parents{},ticks{};
    try{
        while(task){
            check(domain.Owns(task)&&++parents<=2u,"Quick Stunt continuation has actual owner");
            check(word(task)==(parents==1u?QuickStuntSequenceTask::kVtable:CombatEndActionTask::kVtable),"Quick Stunt uses EndAction without animation/approach EndStunt");
            domain.Prepare(task);domain.BeginWaiting(task);
            while(!domain.Ready(task)){check(++ticks<50u,"standalone Stunt completes without AMF");domain.Update(task,.017f);}
            const auto next=domain.ResultEvent(task);bool rejected{};
            try{(void)domain.ResultEvent(task);}catch(const std::logic_error&){rejected=true;}
            check(rejected,"Quick Stunt result transfers once");domain.Cancel(task);task=next;
        }
    }catch(...){if(task&&domain.Owns(task))domain.Cancel(task);throw;}
    check(parents==2u&&source.CurrentStat(8u)==sp-cost&&domain.Casts()==casts+1u,"Quick Stunt charges original SP once and dispatches actual attached skill once");
    check(failures+successes==1u,"actual steal produces one genuine success or failure");
    for(const auto& [id,count]:before)check(inventory.ItemCount(id)==count+picked[id],"actual pickup event matches actual inventory; unrelated stock preserved");
    check(word(inventory.Address()+308u)==money+money_picked,"actual pickup money matches actual inventory counter");
    check(!domain.Count()&&domain.OwnedAllocations()==allocations&&domain.OwnedTexts()==texts&&domain.Subscriptions()==subscriptions,"Quick Stunt parent/child/names/subscriptions retire");
    std::ofstream report(output/"quick-stunt-parent.json");
    report<<"{\"status\":\"passed\",\"direct_task_mode_fixture\":true,\"actual_learned_record\":5507,\"sp_before\":"<<sp
        <<",\"cost\":"<<cost<<",\"sp_after\":"<<source.CurrentStat(8u)<<",\"successes\":"<<successes<<",\"failures\":"<<failures
        <<",\"money_picked\":"<<money_picked<<",\"gom_ticks\":"<<ticks<<",\"parents\":"<<parents
        <<",\"inventory_verified\":true,\"cold_cancel_preserved\":true,\"ownership_retired\":true,\"actual_quick_combat\":false}";
    check(bool(report),"Quick Stunt receipt written");
}
}
