#pragma once
#include "core/combat/native_combat_skill_domain.h"
#include "core/combat/native_combat_actor_skill_runtime.h"
#include "core/combat/native_combat_system_image.h"
#include "core/combat/native_magic_window_records.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/quick_cast_magic_sequence_task.h"
#include "core/combat/combat_end_action_task.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace pal4::test {
// Explicit task/mode fixture on real ordinary-battle actors and original5000.
// No learned-selector, unmodeled startup or complete Quick acceptance claim.
inline void VerifyNativeQuickMagic(NativeCombatSkillDomain& domain,
    NativeCombatActorSkillRuntime& source,NativeCombatActorSkillRuntime& target,
    const NativeMagicWindowRecords& records,NativeCombatSystemImage& image,
    NativeScriptEventRouter& router,unsigned magic_id,bool fatal,const std::filesystem::path& output){
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto word=[](unsigned a){return *reinterpret_cast<const unsigned*>(a);};
    const auto record=reinterpret_cast<unsigned>(records.FindMagic(magic_id));
    check(record&&!image.Mode()&&image.State()>=2u&&image.State()<=5u&&!domain.Count(),"Quick Magic requires actual record and idle active normal domain");
    const auto cost=static_cast<int>(word(record+76u)),mp=source.CurrentStat(9u),hp=target.CurrentStat(7u);
    check(cost>0&&mp>=cost&&hp>0,"Quick Magic uses real sufficient MP and a live target");
    unsigned deaths{};
    const auto token=router.Subscribe(router.Key("ae_become_dead"),3u,[&](unsigned payload){
        if(word(payload)==target.ActorAddress()+716u){
            check(word(payload+4u)==source.ActorAddress()&&image.Mode()==1u&&target.CurrentStat(7u)==0,
                  "original Quick target544 publishes actual source and dead target");++deaths;
        }
    });
    struct Route{NativeScriptEventRouter& router;unsigned token;~Route(){(void)router.Unsubscribe(token);}} route{router,token};
    const auto allocations=domain.OwnedAllocations(),texts=domain.OwnedTexts(),subscriptions=domain.Subscriptions(),casts=domain.Casts();
    struct Mode {NativeCombatSystemImage& image;~Mode(){image.Mode()=0u;}} mode{image};
    image.Mode()=1u;
    auto task=domain.Create(record,target.ActorAddress());
    check(task&&word(task)==QuickCastMagicSequenceTask::kVtable,"actual factory selects QuickCastMagic");
    domain.Cancel(task);
    check(!domain.Count()&&source.CurrentStat(9u)==mp&&target.CurrentStat(7u)==hp,"cold Quick Magic cancellation preserves actual MP/HP");
    task=domain.Create(record,target.ActorAddress());
    unsigned parents{},ticks{};
    try{
        while(task){
            check(domain.Owns(task)&&++parents<=2u,"Quick Magic successor belongs to real domain");
            check(word(task)==(parents==1u?QuickCastMagicSequenceTask::kVtable:CombatEndActionTask::kVtable),"Quick Magic then EndAction order");
            domain.Prepare(task);domain.BeginWaiting(task);
            while(!domain.Ready(task)){check(++ticks<50u,"standalone Magic completes without AMF messages");domain.Update(task,.017f);}
            const auto next=domain.ResultEvent(task);
            bool rejected{};try{(void)domain.ResultEvent(task);}catch(const std::logic_error&){rejected=true;}
            check(rejected,"Quick Magic result transfers once");
            domain.Cancel(task);task=next;
        }
    }catch(...){if(task&&domain.Owns(task))domain.Cancel(task);throw;}
    const auto after=target.CurrentStat(7u);
    check(parents==2u&&source.CurrentStat(9u)==mp-cost,"Quick Magic charges original MP cost once");
    check(domain.Casts()==casts+1u&&after<hp,"actual Quick Magic applies original Skill and damages actual target");
    check(fatal?(after==0&&deaths==1u):(after>0&&deaths==0u),"Quick completion notifies actor544 only for a genuinely defeated target");
    check(!domain.Count()&&domain.OwnedAllocations()==allocations&&domain.OwnedTexts()==texts&&domain.Subscriptions()==subscriptions,
          "Quick Magic parents/child/container/names/subscriptions retire");
    std::ofstream report(output/"quick-magic-parent.json");
    report<<"{\"status\":\"passed\",\"direct_task_mode_fixture\":true,\"magic_id\":"<<magic_id<<",\"mp_before\":"<<mp
        <<",\"cost\":"<<cost<<",\"mp_after\":"<<source.CurrentStat(9u)<<",\"hp_before\":"<<hp<<",\"hp_after\":"<<after
        <<",\"gom_ticks\":"<<ticks<<",\"parents\":"<<parents<<",\"target_death_notifications\":"<<deaths
        <<",\"fatal_expected\":"<<(fatal?"true":"false")<<",\"cold_cancel_preserved\":true,"
        "\"ownership_retired\":true,\"actual_quick_combat\":false}";
    check(bool(report),"Quick Magic receipt written");
}
}
