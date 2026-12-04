#include "core/combat/combat_task_queue.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/native_combat_task_domain.h"
#include "core/scripting/script_task_queue.h"
#include "core/scripting/script_task_queue_sequence.h"
#include "core/characters/actor_manager_player_child_ownership.h"
#include <algorithm>
#include <list>
#include <map>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
struct CombatTaskQueue::Impl final:IScriptTaskQueueSequence,IScriptTaskQueueRuntime {
    struct Entry{std::uint32_t id,task;};
    struct OwnedChild{std::uint32_t task{};std::uint8_t flag{};CombatActorRegistry::Lease lease;};
    CombatActorRegistry& actors;CombatSkillSystemOwner& skills;std::vector<INativeCombatTaskDomain*> domains;
    std::function<void(std::uint32_t)> identity_action;
    std::list<Entry> entries;std::uint32_t next{1},pending{};bool busy{},failed{},updating_child{},registering{},updating{},resetting{},preparing_successor{};
    std::map<std::uint32_t,OwnedChild> owned;
    Impl(CombatActorRegistry& a,CombatSkillSystemOwner& s):actors(a),skills(s){}
    Impl(CombatActorRegistry& a,CombatSkillSystemOwner& s,INativeCombatTaskDomain& d):actors(a),skills(s),domains{&d}{}
    struct Guard{Impl& p;explicit Guard(Impl& p):p(p){if(p.busy)throw std::logic_error("Combat task queue reentered");p.busy=true;}~Guard(){p.busy=false;}};
    auto Find(std::uint32_t e){auto i=std::find_if(entries.begin(),entries.end(),[e](const auto& v){return v.id==e;});if(i==entries.end())throw std::out_of_range("foreign Combat queue entry");return i;}
    INativeCombatTaskDomain* Owner(std::uint32_t t)const{
        INativeCombatTaskDomain* result{};if(!t)return nullptr;
        for(auto* candidate:domains)if(candidate->Owns(t)){if(result)throw std::logic_error("Combat task has multiple owners");result=candidate;}
        return result;
    }
    INativeCombatTaskDomain& Require(std::uint32_t t)const{if(auto* result=Owner(t))return *result;throw std::invalid_argument("foreign Combat task");}
    std::uint32_t End() override{return 0;}
    std::uint32_t First() override{return entries.empty()?0:entries.front().id;}
    std::uint32_t Next(std::uint32_t e) override{auto i=Find(e);++i;return i==entries.end()?0:i->id;}
    std::uint32_t Task(std::uint32_t e) override{return Find(e)->task;}
    bool AppendOwned(std::uint32_t task) override {
        if(!next)throw std::overflow_error("Combat queue identity exhausted");
        try{entries.push_back({next++,task});if(pending==task)pending=0;return true;}catch(const std::bad_alloc&){return false;}
    }
    std::uint32_t EraseOwned(std::uint32_t e) override{auto i=Find(e);DeleteTask(i->task,1);entries.erase(i);return 1;}
    std::uint32_t ReadWord(std::uint32_t) override{throw std::logic_error("Combat queue uses typed entries");}
    void WriteWord(std::uint32_t,std::uint32_t) override{throw std::logic_error("Combat queue uses typed entries");}
    std::uint32_t Allocate(std::uint32_t) override{throw std::logic_error("Combat queue uses typed entries");}
    std::uint32_t Free(std::uint32_t) override{throw std::logic_error("Combat queue uses typed entries");}
    std::uint8_t ReadByte(std::uint32_t address) override {
        if(address>=16)if(auto* owner=Owner(address-16))return owner->Ready(address-16)?1:0;
        if(address>=40)if(auto* owner=Owner(address-40))return owner->Enabled(address-40)?1:0;
        throw std::out_of_range("foreign Combat task flag");
    }
    void WriteByte(std::uint32_t a,std::uint8_t value) override{
        if(a<40)throw std::out_of_range("Combat task flag");
        auto& domain=Require(a-40);
        if(resetting){if(value)throw std::logic_error("Combat reset cannot enable tasks");domain.DisableForReset(a-40);}
        else domain.SetEnabled(a-40,value!=0);
    }
    std::uint32_t EventIdentity(std::uint32_t t) override{auto a=Require(t).Identity(t);if(a && !actors.Contains(a))throw std::invalid_argument("foreign Combat task actor");return a;}
    bool EventProcessed(std::uint32_t t) override{return Require(t).Processed(t);}
    void PrepareEvent(std::uint32_t t) override{
        if(!updating || pending!=t){Require(t).Prepare(t);return;}
        preparing_successor=true;struct Scope{bool& flag;~Scope(){flag=false;}} scope{preparing_successor};
        Require(t).Prepare(t);
    }
    void SetProcessedFlag(std::uint32_t c) override{Require(c-4).BeginWaiting(c-4);}
    void GetSkillSystem() override{if(!skills.SkillSystemAddress())throw std::logic_error("Combat SkillSystem is not constructed");}
    void RunNoOp() override{} // Original same-identity diagnostic nullsub.
    void EndIdentityAction(std::uint32_t actor) override{
        if(!identity_action || !actors.Contains(actor))throw std::logic_error("Combat identity EndAction service not bound");
        identity_action(actor);
    }
    void UpdateContainer(std::uint32_t c,float d) override{
        auto& domain=Require(c-4);updating_child=true;
        struct Restore{bool& value;~Restore(){value=false;}} restore{updating_child};
        domain.Update(c-4,d);
    }
    void StopTask(std::uint32_t t) override{Require(t).Stop(t);}
    std::uint32_t ResultEvent(std::uint32_t t) override{
        const auto result=Require(t).ResultEvent(t);if(result){(void)Require(result);pending=result;}return result;
    }
    void DeleteTask(std::uint32_t t,std::uint32_t f) override{if(f!=1)throw std::invalid_argument("Combat task delete flags");Require(t).Cancel(t);if(pending==t)pending=0;}
    void Assign(std::uint32_t actor,std::uint32_t task){
        if(actors.Kind(actor)!=CombatActorKind::player)throw std::invalid_argument("Combat action child requires a Player");
        if(task){if(Require(task).Identity(task)!=actor)throw std::invalid_argument("Combat child actor identity");
            for(const auto& e:entries)if(e.task==task)throw std::logic_error("Combat child already queued");
            for(const auto& [other,value]:owned)if(other!=actor && value.task==task)throw std::logic_error("Combat child already owned");}
        auto it=owned.find(actor);const bool inserted=it==owned.end();
        if(inserted){if(!task)return;auto lease=actors.Retain(actor);it=owned.emplace(actor,OwnedChild{0,0,std::move(lease)}).first;}
        struct Slot final:IActorManagerOwnedSlotRuntime {
            Impl& p;std::uint32_t actor;OwnedChild& child;
            Slot(Impl& x,std::uint32_t a,OwnedChild& c):p(x),actor(a),child(c){}
            std::uint32_t ReadWord(std::uint32_t a) override {if(a!=actor+1316u)throw std::out_of_range("Combat child pointer");return child.task;}
            void WriteWord(std::uint32_t a,std::uint32_t v) override {if(a!=actor+1316u)throw std::out_of_range("Combat child pointer");child.task=v;}
            std::uint8_t ReadByte(std::uint32_t a) override {if(a!=actor+1312u)throw std::out_of_range("Combat child flag");return child.flag;}
            void WriteByte(std::uint32_t a,std::uint8_t v) override {if(a!=actor+1312u)throw std::out_of_range("Combat child flag");child.flag=v;}
            void DeleteActor(std::uint32_t t,std::uint32_t flags) override {if(t!=child.task || flags!=1u)throw std::logic_error("Combat owned child deletion");p.Require(t).Cancel(t);}
            void Free(std::uint32_t) override {throw std::logic_error("Combat child slot is actor-owned");}
        } slot(*this,actor,it->second);
        try{(void)ActorManagerPlayerChildOwnership::Assign(actor,task,slot);}
        catch(...){if(inserted)owned.erase(it);throw;}
        if(!task)owned.erase(it);
    }
    void Clear(){Guard guard(*this);while(!owned.empty())Assign(owned.begin()->first,0);if(pending)DeleteTask(pending,1);(void)ScriptTaskQueue::Cleanup(*this);failed=false;}
};
CombatTaskQueue::CombatTaskQueue(CombatActorRegistry& a,CombatSkillSystemOwner& s):impl_(std::make_unique<Impl>(a,s)){}
CombatTaskQueue::CombatTaskQueue(CombatActorRegistry& a,CombatSkillSystemOwner& s,INativeCombatTaskDomain& d):impl_(std::make_unique<Impl>(a,s,d)){}
CombatTaskQueue::~CombatTaskQueue(){try{impl_->Clear();}catch(...){std::terminate();}}
std::uint32_t CombatTaskQueue::Register(std::uint32_t t){
    auto& p=*impl_;const bool nested=p.busy && (p.updating_child || p.preparing_successor) && !p.registering;
    if(p.busy && !nested)throw std::logic_error("Combat task queue registration reentered");
    struct Guard{Impl& p;bool nested;Guard(Impl& p,bool n):p(p),nested(n){p.busy=true;p.registering=true;}~Guard(){p.registering=false;if(!nested)p.busy=false;}} guard{p,nested};
    if(p.failed || (p.pending && !(nested && p.preparing_successor && p.pending!=t)))throw std::logic_error("Combat queue requires cleanup");
    (void)p.Require(t);
    if(Contains(t))throw std::logic_error("Combat task already queued");
    return ScriptTaskQueue::RegisterEvent(t,p,p);
}
void CombatTaskQueue::Update(float d){auto& p=*impl_;Impl::Guard guard(p);if(p.failed || p.pending)throw std::logic_error("Combat queue update unavailable");
    p.updating=true;struct Scope{bool& flag;~Scope(){flag=false;}} scope{p.updating};
    try{(void)ScriptTaskQueue::Update(d,p,p);}catch(...){if(p.pending)p.failed=true;throw;}}
void CombatTaskQueue::ResetFlags(){
    auto& p=*impl_;
    if(p.busy){
        if((!p.updating && !p.registering) || p.resetting)throw std::logic_error("Combat reset reentered outside update or registration");
        p.resetting=true;struct Scope{bool& flag;~Scope(){flag=false;}} scope{p.resetting};
        (void)ScriptTaskQueue::ResetFlags(p,p);return;
    }
    Impl::Guard guard(p);(void)ScriptTaskQueue::ResetFlags(p,p);
}
void CombatTaskQueue::CleanupQueued(){auto& p=*impl_;Impl::Guard guard(p);if(p.pending || p.failed)throw std::logic_error("Combat queue cleanup requires a stable queue");(void)ScriptTaskQueue::Cleanup(p);}
void CombatTaskQueue::AssignActorChild(std::uint32_t actor,std::uint32_t task){auto& p=*impl_;Impl::Guard guard(p);p.Assign(actor,task);}
std::uint32_t CombatTaskQueue::ActorChild(std::uint32_t actor)const{auto& p=*impl_;if(p.actors.Kind(actor)!=CombatActorKind::player)throw std::invalid_argument("Combat action child requires a Player");const auto i=p.owned.find(actor);if(i==p.owned.end())return 0;if(!i->second.flag || !p.Owner(i->second.task))throw std::logic_error("Combat action child ownership changed");return i->second.task;}
void CombatTaskQueue::BindDomain(INativeCombatTaskDomain& domain){auto& p=*impl_;Impl::Guard guard(p);if(!p.entries.empty() || !p.owned.empty() || p.pending || p.failed || std::find(p.domains.begin(),p.domains.end(),&domain)!=p.domains.end())throw std::logic_error("Combat queue domain bind requires idle distinct owner");p.domains.push_back(&domain);}
void CombatTaskQueue::UnbindDomain(INativeCombatTaskDomain& domain){auto& p=*impl_;Impl::Guard guard(p);if(!p.entries.empty() || !p.owned.empty() || p.pending || p.failed)throw std::logic_error("Combat queue domain unbind requires idle queue");const auto it=std::find(p.domains.begin(),p.domains.end(),&domain);if(it==p.domains.end())throw std::invalid_argument("foreign Combat queue domain");p.domains.erase(it);}
void CombatTaskQueue::BindIdentityAction(std::function<void(std::uint32_t)> action){auto& p=*impl_;Impl::Guard guard(p);
    if(!action || p.identity_action || !p.entries.empty() || !p.owned.empty() || p.pending || p.failed)throw std::logic_error("Combat identity EndAction cannot be bound");
    p.identity_action=std::move(action);
}
void CombatTaskQueue::UnbindIdentityAction(){auto& p=*impl_;Impl::Guard guard(p);
    if(!p.identity_action || !p.entries.empty() || !p.owned.empty() || p.pending || p.failed)throw std::logic_error("Combat identity EndAction cannot be unbound");
    p.identity_action={};
}
void CombatTaskQueue::Clear(){impl_->Clear();}
std::size_t CombatTaskQueue::Count()const noexcept{return impl_->entries.size();}
std::vector<CombatQueuedTaskObservation> CombatTaskQueue::Observe()const{
    const auto& p=*impl_;if(p.busy)throw std::logic_error("Combat queue observation during dispatch");
    std::vector<CombatQueuedTaskObservation> result;result.reserve(p.entries.size());
    for(const auto& entry:p.entries){auto& domain=p.Require(entry.task);result.push_back({entry.task,domain.Identity(entry.task),domain.Ready(entry.task),domain.Enabled(entry.task)});}
    return result;
}
bool CombatTaskQueue::Contains(std::uint32_t t)const noexcept{return std::any_of(impl_->entries.begin(),impl_->entries.end(),[t](const auto& e){return e.task==t;});}
bool CombatTaskQueue::Uses(const CombatActorRegistry& actors,const CombatSkillSystemOwner& skills)const noexcept{return &impl_->actors==&actors && &impl_->skills==&skills;}
bool CombatTaskQueue::ReadyForRetirement()const noexcept{const auto& p=*impl_;return p.entries.empty() && p.owned.empty() && p.domains.empty() && !p.identity_action && !p.pending && !p.failed && !p.busy;}
bool CombatTaskQueue::IsDispatching()const noexcept{return impl_->busy;}
}
