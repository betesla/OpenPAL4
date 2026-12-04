#pragma once
#include "core/combat/native_combat_attack_actions.h"
#include "core/combat/native_combat_action_children.h"
#include "core/combat/native_combat_actor_skill_runtime.h"
#include "core/combat/native_combat_system_image.h"
#include "core/combat/quick_attack_task.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace pal4::test {
// Explicit task-level fixture on real prepared combat actors. The normal
// encounter/scene/render pipeline remains in use; this is not mode1 acceptance.
inline void VerifyNativeQuickAttackParent(NativeCombatAttackActions& actions,
    NativeCombatActionChildren& children,NativeCombatActorSkillRuntime& source,
    NativeCombatActorSkillRuntime& target,NativeCombatSystemImage& image,
    const std::filesystem::path& output){
    const auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    check(!image.Mode()&&image.State()>=2u&&image.State()<=5u&&actions.Count()==0u&&children.Count()==0u,
          "QuickAttack component starts with idle actual owners in ordinary active battle");
    const auto hp=target.CurrentStat(7u),counter=source.CurrentStat(3u);
    check(hp>0&&counter>=0&&counter<20,"actual source actors have bounded attack count and live target");
    const auto memory=actions.OwnedAllocations(),texts=actions.OwnedTexts();
    struct Mode {std::uint8_t& value;std::uint8_t old;~Mode(){value=old;}} mode{image.Mode(),image.Mode()};
    image.Mode()=1u; // Select the real Quick factory only for this explicit component fixture.
    unsigned task{},attacks{},ends{},ticks{};
    try{
        task=actions.Create(source.ActorAddress(),target.ActorAddress(),0u);
        check(task!=0u,"real QuickAttack factory constructs task");
        while(task){
            check(actions.Owns(task),"nonfatal quick continuation remains with its actual owner");
            const auto kind=*reinterpret_cast<const unsigned*>(task);
            check(kind==QuickAttackTask::kVtable||kind==QuickAttackEndTask::kVtable,"original quick parent vtable");
            if(kind==QuickAttackTask::kVtable)++attacks;else ++ends;
            check(attacks<22&&ends<=1,"original quick continuation terminates");
            actions.Prepare(task);actions.BeginWaiting(task);
            while(!actions.Ready(task)){check(++ticks<150,"quick GOM child naturally completes");actions.Update(task,.017f);}
            const auto next=actions.ResultEvent(task);
            bool repeated{};try{(void)actions.ResultEvent(task);}catch(const std::logic_error&){repeated=true;}
            check(repeated,"quick successor transfers once");
            actions.Cancel(task);task=next;
        }
    }catch(...){if(task&&actions.Owns(task))actions.Cancel(task);throw;}
    check(attacks==unsigned(counter)+1u&&ends==1u&&source.CurrentStat(3u)==0,"actual actor counter drives repeat and quick-end branches");
    check(actions.Count()==0u&&children.Count()==0u&&actions.OwnedAllocations()==memory&&actions.OwnedTexts()==texts,
          "quick parents, children, containers and names retire");
    std::ofstream report(output/"quick-attack-parent.json");
    report<<"{\"status\":\"passed\",\"scope\":\"QuickAttack component on actual normal-battle actors\","
          "\"actual_actor_data\":true,\"direct_task_fixture\":true,\"mode_selection_fixture\":true,"
          "\"initial_counter\":"<<counter<<",\"attacks\":"<<attacks<<",\"end_tasks\":"<<ends<<",\"gom_ticks\":"<<ticks
          <<",\"target_hp_before\":"<<hp<<",\"target_hp_after\":"<<target.CurrentStat(7u)
          <<",\"ownership_retired\":true,\"actual_quick_combat\":false,\"all_ui_migrated\":false}";
    check(bool(report),"quick parent evidence written");
}
}
