#include "core/combat/quick_end.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_roster.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_task_queue.h"
#include "core/scripting/native_script_event_router.h"
#include <iostream>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
// Destructive controlled diagnostic on a freshly started original encounter.
// Every supplied dependency belongs to that same actual Combat session.
void TestChapterCombatQuickEndOriginal(ChapterCombatSystemOwner& system,CombatStartOwner& start,
    CombatSkillSystemOwner& skill_owner,CombatSkillExecution& skills,CombatTaskQueue& queue,ICombatDeathLifecycle& death,
    NativeScriptEventRouter& router,ICombatQuickEndFled& fled){
    if(system.Frame().phase<2u || system.Frame().phase>5u || !start.StageEntry())
        throw std::logic_error("original QuickEnd fixture needs an active Combat stage");
    auto& roster=start.Roster();auto& stage=*start.StageEntry();
    if(roster.Monsters().empty())throw std::logic_error("original QuickEnd fixture has no Monsters");
    std::vector<std::uint32_t> monsters;
    for(std::size_t i=0;i<roster.Monsters().size();++i)monsters.push_back(roster.MonsterActor(i));
    unsigned outcome_count{};
    const auto subscription=router.Subscribe(router.Key("combat_over"),3u,[&](std::uint32_t payload){
        if(system.Memory().ReadDword(payload)!=1u)throw std::logic_error("QuickEnd emitted a foreign combat outcome");
        ++outcome_count;
    });
    struct Unsubscribe{NativeScriptEventRouter& router;std::uint32_t token;~Unsubscribe(){(void)router.Unsubscribe(token);}} unsubscribe{router,subscription};
    ChapterCombatQuickEnd quick(system,start,skill_owner,skills,queue,death,router,fled);
    const auto candidate=quick.CreateCandidate(500u);
    if(quick.CandidateCount(candidate)!=static_cast<std::int32_t>(stage.PlayerStage().size()))
        throw std::logic_error("QuickEnd candidate count differs from actual Player stage");
    if(!stage.PlayerStage().empty() && quick.CandidateActor(candidate)!=stage.PlayerStage().front())
        throw std::logic_error("QuickEnd candidate differs from actual Player stage first actor");
    quick.ReleaseCandidate(candidate,1u);
    quick.DispatchEvent("quick_end",0u);
    for(const auto actor:monsters){
        if(!start.Registry().Contains(actor) || start.Registry().Monster(actor).CurrentStat(7u)!=0 ||
           start.Registry().Monster(actor).FacetState()!=4u)
            throw std::logic_error("QuickEnd did not kill an actual first-roster Monster");
    }
    if(!outcome_count || queue.Count()!=0u)throw std::logic_error("QuickEnd did not finish the actual task queue and outcome");
    quick.Close();
    std::cout<<"original QuickEnd: Monsters="<<monsters.size()<<" result-events="<<outcome_count<<'\n';
}
}
