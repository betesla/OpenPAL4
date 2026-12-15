#include "core/combat/roster_retirement.h"
#include "core/combat/combat_start_owner.h"
#include "core/characters/actor_manager_effect_cleanup.h"
#include <stdexcept>
#include <set>
#include <vector>

namespace pal4::portable {
struct ChapterCombatRosterRetirement::Impl final {
    CombatStartOwner& start;Resolve resolve;std::function<void()> retire_effects;bool busy{},complete{};
    std::vector<std::uint32_t> actors;std::size_t next{};std::set<std::uint32_t> released;
    Impl(CombatStartOwner& s,Resolve r):start(s),resolve(std::move(r)){
        if(!resolve)throw std::invalid_argument("Combat retirement requires effect owners");
    }
    void Snapshot(){
        auto& roster=start.Roster();std::vector<std::uint32_t> values;
        values.reserve(roster.Players().size()+roster.Monsters().size());
        for(const auto& player:roster.Players())values.push_back(player.actor);
        for(std::size_t i=0;i<roster.Monsters().size();++i)values.push_back(roster.MonsterActor(i));
        actors=std::move(values);
    }
    void Release(std::uint32_t actor){
        auto& registry=start.Registry();auto lease=registry.Retain(actor);
        auto* stage=start.StageEntry();if(!stage)throw std::logic_error("Combat retirement stage is absent");
        auto source=resolve(actor);if(!source.image || !source.runtime)throw std::logic_error("Combat retirement effect owner is absent");
        class Runtime final : public IActorManagerEffectCleanupRuntime {
            IActorManagerEffectCleanupRuntime& next;CombatStageEntry& stage;CombatSystemManagerEvents& manager;
            CombatActorKind kind;std::uint32_t actor,image;
        public:
            Runtime(IActorManagerEffectCleanupRuntime& n,CombatStageEntry& s,CombatSystemManagerEvents& m,
                    CombatActorKind k,std::uint32_t a,std::uint32_t i):next(n),stage(s),manager(m),kind(k),actor(a),image(i){}
            std::uint32_t ReadWord(std::uint32_t a) override{return next.ReadWord(a);}
            void WriteWord(std::uint32_t a,std::uint32_t v) override{
                if(a==image+832u){if(v)throw std::invalid_argument("Combat retirement turn reset");manager.SetTurnCount(actor,0);}
                else next.WriteWord(a,v);
            }
            std::uint32_t NilNode() override{return next.NilNode();}
            std::uint32_t AdvanceTreeCursor(std::uint32_t a) override{return next.AdvanceTreeCursor(a);}
            void ResetDynamicEffect(std::uint32_t a) override{next.ResetDynamicEffect(a);}
            void ClearTreeRange(std::uint32_t a,std::uint32_t b) override{next.ClearTreeRange(a,b);}
            void EraseTreeNode(std::uint32_t a,std::uint32_t b) override{next.EraseTreeNode(a,b);}
            void UpdateEffect(std::uint32_t a) override{next.UpdateEffect(a);}
            std::uint32_t InvokeActorSlot(std::uint32_t a,std::uint32_t slot,std::uint32_t argument) override{
                if(a!=image)throw std::invalid_argument("foreign Combat retirement actor");
                if(slot==576u && argument==0u){
                    if(kind==CombatActorKind::player)stage.LeavePlayer(actor);else stage.LeaveMonster(actor);
                    return 0u;
                }
                if(slot==24u && argument==6u)return next.InvokeActorSlot(a,slot,argument);
                throw std::invalid_argument("foreign Combat retirement slot");
            }
        } runtime(*source.runtime,*stage,start.ManagerEvents(),registry.Kind(actor),actor,source.image);
        (void)ActorManagerEffectCleanup::Release(source.image,runtime);
    }
};
ChapterCombatRosterRetirement::ChapterCombatRosterRetirement(CombatStartOwner& start,Resolve resolver)
    :impl_(std::make_unique<Impl>(start,std::move(resolver))){}
void ChapterCombatRosterRetirement::SetEffectRetirement(std::function<void()> retire){impl_->retire_effects=std::move(retire);}
ChapterCombatRosterRetirement::~ChapterCombatRosterRetirement()=default;
void ChapterCombatRosterRetirement::ReleaseActor(std::uint32_t actor){
    auto& p=*impl_;if(p.complete || p.busy)throw std::logic_error("Combat actor retirement unavailable");
    if(p.released.contains(actor))return;
    struct Guard{bool& value;~Guard(){value=false;}} guard{p.busy};p.busy=true;
    const auto [it,inserted]=p.released.insert(actor);
    try { p.Release(actor); } catch(...) { if(inserted)p.released.erase(it); throw; }
}
void ChapterCombatRosterRetirement::ReleaseConditionalActor(std::uint32_t actor){
    auto& p=*impl_;
    if(p.complete || p.busy)throw std::logic_error("Combat conditional retirement unavailable");
    struct Guard{bool& value;~Guard(){value=false;}} guard{p.busy};
    p.busy=true;
    p.Release(actor);
}
void ChapterCombatRosterRetirement::Run(){
    auto& p=*impl_;if(p.complete)return;if(p.busy)throw std::logic_error("Combat roster retirement reentered");
    struct Guard{bool& value;~Guard(){value=false;}} guard{p.busy};p.busy=true;
    if(p.actors.empty() && p.next==0u)p.Snapshot();
    while(p.next<p.actors.size()){
        const auto actor=p.actors[p.next];
        if(!p.released.contains(actor)){
            const auto [it,inserted]=p.released.insert(actor);
            try { p.Release(actor); } catch(...) { if(inserted)p.released.erase(it); throw; }
        }
        ++p.next;
    }
    const auto* stage=p.start.StageEntry();
    if(!stage || !stage->PlayerStage().empty() || !stage->Stage().empty() || p.start.ManagerEvents().Count())
        throw std::logic_error("Combat retirement leave events did not drain the stage and manager");
    if(p.retire_effects)p.retire_effects();
    p.start.RetireAfterLeave();p.complete=true;
}
}
