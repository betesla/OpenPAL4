#include "core/combat/quick_end.h"
#include "core/combat/combat_state_reset.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_roster.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_task_queue.h"
#include <bit>
#include <limits>
#include <map>
#include <stdexcept>

namespace pal4::portable {
struct ChapterCombatQuickEnd::Impl final : ICombatStateResetServices {
    ChapterCombatSystemOwner& system;CombatStartOwner& start;CombatSkillExecution& skills;
    CombatTaskQueue& queue;ICombatDeathLifecycle& death;NativeScriptEventRouter& router;ICombatQuickEndFled& fled;
    struct Candidate {CombatStageEntry* stage;};
    std::map<std::uint32_t,Candidate> candidates;std::uint32_t next{1},subscription{},monster_cursor{};
    std::size_t monster_index{};CombatRoster* monster_roster{};bool busy{},closed{};
    Impl(ChapterCombatSystemOwner& s,CombatStartOwner& a,CombatSkillSystemOwner& owner,CombatSkillExecution& sk,CombatTaskQueue& q,
         ICombatDeathLifecycle& d,NativeScriptEventRouter& r,ICombatQuickEndFled& f)
        :system(s),start(a),skills(sk),queue(q),death(d),router(r),fled(f){
        if(!owner.IsConstructed() || !skills.Uses(start.Registry(),owner) || !queue.Uses(start.Registry(),owner) || !skills.SkillSystemAddress())
            throw std::logic_error("QuickEnd requires the same live SkillSystem, registry and task queue");
        subscription=router.Subscribe(router.Key("quick_end"),2u,[this](std::uint32_t){Handle();});
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
    void Ready()const{if(closed)throw std::logic_error("QuickEnd owner is closed");}
    CombatStageEntry& Stage()const{auto* stage=start.StageEntry();if(!stage)throw std::logic_error("QuickEnd requires live Combat stage");return *stage;}
    Candidate& Cursor(std::uint32_t token){Ready();auto it=candidates.find(token);if(it==candidates.end() || it->second.stage!=&Stage())throw std::invalid_argument("foreign QuickEnd candidate iterator");return it->second;}
    void Handle(){
        Ready();if(busy)throw std::logic_error("QuickEnd event reentered");busy=true;
        struct Guard{bool& value;~Guard(){value=false;}} guard{busy};CombatStateReset::Advance(*this);
    }
    bool Active()override{return system.Frame().phase>=2u && system.Frame().phase<=5u;}
    void TouchSkillSystem()override{if(!skills.SkillSystemAddress())throw std::logic_error("QuickEnd SkillSystem is unavailable");}
    void ResetTaskFlags()override{queue.ResetFlags();}
    void CleanupTaskQueue()override{queue.CleanupQueued();}
    std::uint32_t FirstMonsterIterator()override{
        if(monster_cursor)throw std::logic_error("QuickEnd Monster cursor reentered");
        monster_roster=&start.Roster();monster_index=0;monster_cursor=1;return monster_cursor;
    }
    void RequireMonsterCursor(std::uint32_t token){
        if(!busy || token!=monster_cursor || !monster_roster || &start.Roster()!=monster_roster)
            throw std::invalid_argument("foreign QuickEnd Monster cursor");
    }
    bool IteratorAtEnd(std::uint32_t token)override{RequireMonsterCursor(token);return monster_index>=monster_roster->Monsters().size();}
    std::uint32_t IteratorCurrent(std::uint32_t token)override{RequireMonsterCursor(token);return monster_roster->MonsterActor(monster_index);}
    void IteratorAdvance(std::uint32_t token)override{RequireMonsterCursor(token);if(monster_index<monster_roster->Monsters().size())++monster_index;}
    void DestroyIterator(std::uint32_t token)override{RequireMonsterCursor(token);monster_cursor=0;monster_roster=nullptr;monster_index=0;}
    std::uint32_t ActorProperty(std::uint32_t actor,std::uint32_t index)override{
        if(index!=7u || start.Registry().Kind(actor)!=CombatActorKind::monster)throw std::invalid_argument("QuickEnd Monster property");
        return std::bit_cast<std::uint32_t>(start.Registry().Monster(actor).CurrentStat(index));
    }
    void ApplyPropertyDelta(std::uint32_t actor,std::uint32_t index,std::uint32_t bits)override{
        if(index!=7u || start.Registry().Kind(actor)!=CombatActorKind::monster)throw std::invalid_argument("QuickEnd Monster property delta");
        (void)start.Registry().Monster(actor).Damage().AddCurrent(index,std::bit_cast<std::int32_t>(bits));
    }
    void ResetActor(std::uint32_t actor,std::uint32_t cause)override{
        if(actor!=cause || start.Registry().Kind(actor)!=CombatActorKind::monster)throw std::invalid_argument("QuickEnd Monster death cause");
        death.BecomeDead(actor,cause);
    }
    void DispatchCombatOverOne()override{Dispatch("combat_over",1u);}
    void Dispatch(std::string_view name,std::uint32_t value){
        auto& memory=system.Memory();const auto token=memory.Allocate(4u);
        struct Guard{ObjectMemory& memory;std::uint32_t token;~Guard(){(void)memory.Free(token);}} guard{memory,token};
        memory.WriteDword(token,value);(void)router.Dispatch(name,token);
    }
    void Close(){
        if(closed)return;
        if(busy || monster_cursor || !candidates.empty())throw std::logic_error("QuickEnd still dispatching or has live cursors");
        if(subscription && !router.Unsubscribe(subscription))throw std::logic_error("QuickEnd subscription disappeared");
        subscription=0;closed=true;
    }
};
ChapterCombatQuickEnd::ChapterCombatQuickEnd(ChapterCombatSystemOwner& s,CombatStartOwner& a,CombatSkillSystemOwner& owner,CombatSkillExecution& sk,
    CombatTaskQueue& q,ICombatDeathLifecycle& d,NativeScriptEventRouter& r,ICombatQuickEndFled& f)
    :impl_(std::make_unique<Impl>(s,a,owner,sk,q,d,r,f)){}
ChapterCombatQuickEnd::~ChapterCombatQuickEnd()=default;
std::uint32_t ChapterCombatQuickEnd::CreateCandidate(std::uint32_t bucket){auto& p=*impl_;p.Ready();
    if(bucket>=1000u || p.busy || !p.next)throw std::invalid_argument("invalid QuickEnd candidate creation");
    const auto token=p.next++;p.candidates.emplace(token,Impl::Candidate{&p.Stage()});return token;
}
std::int32_t ChapterCombatQuickEnd::CandidateCount(std::uint32_t token){auto& p=*impl_;const auto size=p.Cursor(token).stage->PlayerStage().size();
    if(size>static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))throw std::overflow_error("QuickEnd Player stage count");
    return static_cast<std::int32_t>(size);
}
std::uint32_t ChapterCombatQuickEnd::CandidateActor(std::uint32_t token){auto& p=*impl_;auto& stage=*p.Cursor(token).stage;
    if(stage.PlayerStage().empty())throw std::out_of_range("QuickEnd Player stage is empty");
    return stage.PlayerStage().front();
}
void ChapterCombatQuickEnd::RunCandidate(std::uint32_t actor){auto& p=*impl_;p.Ready();
    if(p.busy || p.start.Registry().Kind(actor)!=CombatActorKind::player)throw std::invalid_argument("QuickEnd Fled actor");
    auto& stage=p.Stage();if(p.candidates.empty() || stage.PlayerStage().empty() || stage.PlayerStage().front()!=actor)
        throw std::invalid_argument("QuickEnd Fled actor is not the current stage candidate");
    auto lease=p.start.Registry().Retain(actor);p.busy=true;
    struct Guard{bool& value;~Guard(){value=false;}} guard{p.busy};p.fled.Fled(actor);
}
void ChapterCombatQuickEnd::ReleaseCandidate(std::uint32_t token,std::uint32_t flag){auto& p=*impl_;(void)p.Cursor(token);
    if(flag!=1u)throw std::invalid_argument("QuickEnd candidate deleting flag");
    p.candidates.erase(token);
}
void ChapterCombatQuickEnd::DispatchEvent(std::string_view name,std::uint32_t payload){auto& p=*impl_;p.Ready();
    if(name!="quick_end" && name!="close_system")throw std::invalid_argument("unsupported Combat update event");
    p.Dispatch(name,payload);
}
void ChapterCombatQuickEnd::Close(){impl_->Close();}
}
