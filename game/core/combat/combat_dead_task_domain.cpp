#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_task_queue.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include "core/effects/effect_playback.h"
#include "core/combat/combat_dead_sequence_task.h"
#include "core/combat/combat_action_factory.h"
#include "core/combat/combat_fatal_sequence_runtime.h"
#include "core/combat/combat_fatal_child_creation.h"
#include "core/combat/combat_wounded_death_factory.h"
#include "core/combat/combat_wounded_sequence_task.h"
#include "core/combat/combat_fend_off_sequence_task.h"
#include "core/combat/combat_script_task_operations.h"
#include "core/combat/combat_status_tasks.h"
#include "core/combat/combat_result_child_tasks.h"
#include "core/combat/combat_action_task_operations.h"
#include "core/combat/dead_effect_task.h"
#include "core/tasks/fade_off_task.h"
#include "core/combat/native_skill_numeric.h"
#include "core/tasks/gom_task_base.h"
#include "core/tasks/gom_task_container.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <map>
#include <limits>
#include <cmath>
#include <span>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
struct CombatDeadTaskDomain::Impl final:IFendOffDeathFactoryRuntime,IWoundedDeathFactoryRuntime,
    IFatalSequenceRuntime,IFatalChildCreationRuntime,IGomTaskBaseRuntime,IGomTaskContainerRuntime,
    ICombatScriptTaskRuntime,ICombatStatusTaskRuntime,ICombatResultChildRuntime {
    struct Image{std::uint32_t vtable{};GomTaskContainerState container{};std::array<std::byte,32> tail{};};
    static_assert(sizeof(Image)==52);
    struct Parent{Image image;CombatActorRegistry::Lease actor,cause;std::vector<std::uint32_t> unlinked;pal4::INativeCombatTaskDomain* successor_owner{};bool prepared{},waiting{};};
    struct Child{GomTaskBaseState base;std::array<std::byte,24> tail{};};
    static_assert(sizeof(Child)==84);
    ChapterCombatSystemOwner& system;CombatActorRegistry& actors;CombatSkillExecution& execution;
    CombatActorActionEvents& actions;CombatActorStateQueries& states;CombatTaskQueue& queue;ICombatDeathLifecycle& lifecycle;EffectPlayback* effects;
    ObjectMemory& memory;std::map<std::uint32_t,std::unique_ptr<Parent>> parents;
    std::map<std::uint32_t,std::unique_ptr<Child>> children;std::uint32_t preparing{};bool closed{};
    GomTaskBase base{*this};GomTaskContainer gom{*this,base};
    static constexpr std::uint32_t kActorBase=0x80000000u,kStride=0x1000u;
    Impl(ChapterCombatSystemOwner& s,CombatActorRegistry& a,CombatSkillExecution& e,
         CombatActorActionEvents& x,CombatActorStateQueries& q,CombatTaskQueue& t,ICombatDeathLifecycle& l,EffectPlayback* fx)
        :system(s),actors(a),execution(e),actions(x),states(q),queue(t),lifecycle(l),effects(fx),memory(s.Memory()){}
    std::uint32_t Actor(std::uint32_t address)const{
        if(address<=kActorBase || (address-kActorBase)%kStride)throw std::invalid_argument("invalid death actor token");
        const auto id=(address-kActorBase)/kStride;if(!actors.Contains(id))throw std::invalid_argument("retired death actor");return id;
    }
    Parent& ParentAt(std::uint32_t a)const{const auto i=parents.find(a);if(i==parents.end())throw std::out_of_range("foreign death parent");return *i->second;}
    Child& ChildAt(std::uint32_t a)const{const auto i=children.find(a);if(i==children.end())throw std::out_of_range("foreign death child");return *i->second;}
    bool CombatInactive()override{return system.ReadByte(system.Token()+516u)!=0;}
    std::uint32_t Allocate(std::uint32_t size)override{
        if(size==52u){auto p=std::make_unique<Parent>();auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&p->image,1)));try{parents.emplace(a,std::move(p));}catch(...){memory.UnmapBorrowed(a);throw;}return a;}
        if(size!=72u && size!=68u && size!=64u && size!=80u && size!=84u)throw std::logic_error("unsupported death child allocation");
        auto p=std::make_unique<Child>();auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(p.get(),1)).first(size));try{children.emplace(a,std::move(p));}catch(...){memory.UnmapBorrowed(a);throw;}return a;
    }
    void Free(std::uint32_t a)override{memory.UnmapBorrowed(a);if(parents.erase(a)+children.erase(a)!=1u)throw std::logic_error("foreign death allocation");}
    void InitializeContainer(std::uint32_t a)override{(void)gom.Initialize(ParentAt(a-4u).image.container,0u);}
    void DestroyContainer(std::uint32_t a)override{(void)gom.Destroy(ParentAt(a-4u).image.container);}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==0x8f965cu || a==0x8f96d0u || a==0x8f9620u || a==0x8f9748u || a==0x8f975cu)return a;
        if(a>kActorBase && (a-kActorBase)%kStride==804u)return actors.Kind(Actor(a-804u))==CombatActorKind::player?1u:2u;
        return memory.ReadDword(a);
    }
    std::uint8_t ReadByte(std::uint32_t a)override{return memory.ReadByte(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{memory.WriteByte(a,v);}
    void SetNameErrorFlag(std::uint32_t,std::uint8_t)override{}
    bool AllocateName(std::uint32_t h,std::uint32_t n,std::uint8_t)override{auto a=memory.Allocate(n+1u);memory.WriteDword(h+4u,a);memory.WriteDword(h+8u,n);memory.WriteDword(h+12u,n);return true;}
    void CopyName(std::uint32_t h,std::string_view s)override{auto a=memory.ReadDword(h+4u);for(std::size_t i=0;i<s.size();++i)memory.WriteByte(a+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(s[i]));memory.WriteByte(a+static_cast<std::uint32_t>(s.size()),0);}
    void CleanupName(std::uint32_t h)override{auto a=memory.ReadDword(h+4u);if(a)(void)memory.Free(a);memory.WriteDword(h+4u,0);}
    bool ActorCheckStateThree(std::uint32_t a)override{return states.SecondaryState(Actor(a))==3u;}
    void SetActorState(std::uint32_t a,std::uint32_t state,std::uint32_t notify)override{actions.SetState(Actor(a),state,notify!=0);}
    std::uint32_t CreateChildTask(std::uint32_t factory)override{
        if(!preparing)throw std::logic_error("death child outside preparation");
        const auto a=factory==0x845de0u?FatalEventChildTask::Create(*this):factory==0x845decu?FatalEndChildTask::Create(*this):
            factory==0x845d34u?FleeCandidateChildTask::Create(*this):factory==0x845de4u?FatalFirstFinalChildTask::Create(*this):
            factory==0x845de8u?FatalFinishChildTask::Create(*this):0u;
        if(!a)throw std::logic_error("active Dead visual child is not bound");
        try{ParentAt(preparing).unlinked.push_back(a);}catch(...){DeleteTask(a,1);throw;}return a;
    }
    void AddTaskAndInitialize(std::uint32_t c,std::uint32_t child,std::uint32_t text,const std::array<std::uint32_t,3>& timing)override{
        if(c!=preparing+4u || (text!=0x8f965cu && text!=0x8f96d0u && text!=0x8f9620u && text!=0x8f9748u && text!=0x8f975cu))throw std::invalid_argument("death child configuration");
        auto& p=ParentAt(preparing);auto i=std::find(p.unlinked.begin(),p.unlinked.end(),child);if(i==p.unlinked.end())throw std::logic_error("foreign death child");
        const char* name=text==0x8f965cu?"DataOperateTask":text==0x8f96d0u?"DeadTask":text==0x8f9620u?"ChangeActionTask":text==0x8f9748u?"DeadEffectTask":"FadeOffTask";
        (void)gom.AddTaskAndInitialize(p.image.container,c,TaskAt(child),child,name,{timing[0],std::bit_cast<float>(timing[1]),std::bit_cast<float>(timing[2])});p.unlinked.erase(i);
    }
    std::uint32_t EventDataByIndex(std::uint32_t i)override{if(i!=43u)throw std::invalid_argument("death event index");return execution.DeathEventDescriptor();}
    void AssignText(std::uint32_t header,std::uint32_t source)override{if(source!=0x8fa35cu)throw std::invalid_argument("death animation source");(void)AllocateName(header,3u,1u);CopyName(header,"z12");}
    void SetMessage(std::uint32_t,std::uint32_t)override{throw std::logic_error("death message not bound");}
    void ConstructBase(std::uint32_t a)override{(void)base.Construct(ChildAt(a).base);}
    void DestroyBase(std::uint32_t a)override{(void)base.Destroy(ChildAt(a).base);}
    void ConstructNameNode(std::uint32_t)override{throw std::logic_error("death message child not bound");}
    void ResetNameNode(std::uint32_t)override{throw std::logic_error("death message child not bound");}
    std::uint32_t AllocateMemory(std::uint32_t n)override{return memory.Allocate(n);}
    std::uint32_t FreeMemory(std::uint32_t a)override{return memory.Free(a);}
    void CopyCString(std::uint32_t a,const char* s,std::uint32_t n)override{for(std::uint32_t i=0;i<n;++i)memory.WriteByte(a+i,static_cast<std::uint8_t>(s[i]));}
    GomTaskBaseState& TaskAt(std::uint32_t a)override{return ChildAt(a).base;}
    void DeleteTask(std::uint32_t a,std::uint32_t flags)override{if(flags!=1u)throw std::invalid_argument("death child flags");if(TaskAt(a).vtable==FleeCandidateChildTask::kVtable)CleanupName(a+64u);(void)base.Destroy(TaskAt(a));Free(a);}
    bool IsWaitComplete(std::uint32_t a)override{return base.IsWaitComplete(TaskAt(a));}
    void BeginRun(std::uint32_t a)override;
    void Tick(std::uint32_t a,float delta)override;
    bool IsDurationComplete(std::uint32_t a)override{return GomTaskBase::IsDurationComplete(TaskAt(a));}
    void Finish(std::uint32_t)override{}
    void FireEvent(std::uint32_t event,std::uint32_t actor,std::uint32_t bits)override{if(event!=execution.DeathEventDescriptor() || bits!=0x40400000u)throw std::invalid_argument("death event descriptor");execution.ApplyDeathEvent(Actor(actor));}
    void SetProtectTarget(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("death task cannot protect");}
    void CallActor(std::uint32_t actor,std::uint32_t slot,std::uint32_t cause)override{if(slot!=544u)throw std::invalid_argument("death actor slot");lifecycle.BecomeDead(Actor(actor),Actor(cause));}
    void SetStateOne(std::uint32_t)override{throw std::logic_error("death task cannot set state one");}
    ICombatSceneModel& Model(std::uint32_t address){const auto id=Actor(address);return actors.Kind(id)==CombatActorKind::player?actors.Player(id).Cache().CurrentSceneModel():actors.Monster(id).ModelBinding().SceneModel();}
    struct Visual;struct Action;
    std::uint32_t Adopt(std::uint32_t a){if(!a)return 0;try{auto& p=ParentAt(a);p.actor=actors.Retain(Actor(memory.ReadDword(a+44u)));p.cause=actors.Retain(Actor(memory.ReadDword(a+48u)));}catch(...){Cancel(a);throw;}return a;}
    void Cancel(std::uint32_t a){auto& p=ParentAt(a);if(p.successor_owner){const auto next=memory.ReadDword(a+36u);if(!next || !p.successor_owner->Owns(next))throw std::logic_error("dead successor ownership changed");p.successor_owner->Cancel(next);p.successor_owner=nullptr;memory.WriteDword(a+36u,0u);}for(auto child:p.unlinked)DeleteTask(child,1u);p.unlinked.clear();(void)gom.Destroy(p.image.container);CleanupName(a+20u);Free(a);}
};
struct CombatDeadTaskDomain::Impl::Action final:ICombatActionTaskRuntime {
    Impl& p;explicit Action(Impl& owner):p(owner){}
    std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}
    std::uint8_t ReadByte(std::uint32_t a)override{return p.ReadByte(a);}
    std::string ReadCString(std::uint32_t a)override{std::string result;for(unsigned i=0;i<256;++i){auto c=p.memory.ReadByte(a+i);if(!c)return result;result.push_back(static_cast<char>(c));}throw std::length_error("death action name");}
    std::uint32_t SkillSystem()override{return p.execution.SkillSystemAddress();}
    std::uint32_t GlobalSystem()override{throw std::logic_error("death action global system unavailable");}
    void SetActorTarget(std::uint32_t actor,std::uint32_t header,std::uint8_t mode)override{
        if(mode)throw std::invalid_argument("death action mode");
        const auto id=p.Actor(actor);const auto name=ReadCString(p.memory.ReadDword(header+4u));
        const auto touch=[&]{(void)p.execution.SkillSystemAddress();};
        if(p.actors.Kind(id)==CombatActorKind::player)p.actors.Player(id).Cache().PlayAction(name,mode,touch);
        else p.actors.Monster(id).ModelBinding().PlayAction(name,mode,touch);
    }
    void StartActorAction(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("death action start not used");}
    std::string GetAnimationName(std::uint32_t)override{throw std::logic_error("death action query not used");}
    std::int32_t GetAnimationFlag(std::uint32_t)override{throw std::logic_error("death animation query not used");}
    int CompareInsensitive(std::string_view,std::string_view)override{throw std::logic_error("death action comparison not used");}
};
struct CombatDeadTaskDomain::Impl::Visual final:IDeadEffectTaskRuntime,IFadeOffTaskRuntime {
    Impl& p;Point3 position{0,1,1},scale{1,1,1};EffectPlayback::Handle effect{0xffffffffu,0};
    explicit Visual(Impl& owner):p(owner){}
    std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{p.WriteWord(a,v);}
    float ReadFloat(std::uint32_t a)override{
        if(a>kActorBase && (a-kActorBase)%kStride==0x800u+620u){
            const auto actor=a-0x800u-620u;const auto sphere=ActorBindSphere(p.Model(actor).View().actor);
            if(!sphere)throw std::logic_error("death model bound sphere unavailable");
            return (*sphere)[3];
        }
        return std::bit_cast<float>(p.ReadWord(a));
    }
    void WriteFloat(std::uint32_t a,float v)override{p.WriteWord(a,std::bit_cast<std::uint32_t>(v));}
    void SetActorState(std::uint32_t a,std::uint32_t state,std::uint32_t mode)override{p.SetActorState(a,state,mode);}
    std::int32_t FloatToLong(float value)override{return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(TruncateSkillFloat(value)));}
    std::uint32_t ActorFacet(std::uint32_t a)override{(void)p.Model(a);return a+0x800u;}
    std::uint32_t SetFacetColor(std::uint32_t facet,std::uint32_t color)override{p.Model(facet-0x800u).SetMaterialColor(color);return facet;}
    std::uint32_t CombatSystem()override{return p.system.Token();}
    std::uint32_t CombatCamera(std::uint32_t c)override{if(c!=p.system.Token() || !p.effects)throw std::logic_error("death effect group unavailable");return 1u;}
    DeadEffectHandle CreateEffect(std::uint32_t group,std::uint32_t name,std::uint32_t pos,std::uint32_t repeat,std::uint32_t flags)override{
        if(group!=1u || name!=DeadEffectTask::kEffectName || pos!=DeadEffectTask::kEffectPosition || repeat!=1u || flags || !p.effects)throw std::invalid_argument("death effect creation arguments");
        effect=p.effects->CreateUnpausedAt("EFF6",position,1,false);return {effect.id,effect.system};
    }
    std::uint32_t ChildPosition(std::uint32_t a)override{(void)p.Model(a);return a+0x900u;}
    void UpdatePosition(const DeadEffectHandle&,std::uint32_t pos,std::uint8_t mode)override{if(mode)throw std::invalid_argument("death effect position mode");position=p.Model(pos-0x900u).View().position;}
    void UpdateScale(const DeadEffectHandle&,const std::array<float,3>& value,std::uint8_t mode)override{if(mode)throw std::invalid_argument("death effect scale mode");scale=value;}
    void FinalizeEffect(const DeadEffectHandle&)override{if(p.effects->Contains(effect)){p.effects->SetTransform(effect,position,{0,0,0},scale);(void)p.effects->BeginWaiting(effect);}}
    void ResetTemporaryEffect(DeadEffectHandle& h)override{h={0xffffffffu,0};}
};
void CombatDeadTaskDomain::Impl::BeginRun(std::uint32_t a){
    const auto kind=TaskAt(a).vtable;
    if(kind==FatalEventChildTask::kVtable){(void)CombatScriptTaskOperations::FireEvent(a,*this);return;}
    if(kind==FatalEndChildTask::kVtable){(void)CombatStatusTasks::Dead(a,*this);return;}
    if(kind==FleeCandidateChildTask::kVtable){Action action(*this);(void)CombatActionTaskOperations::SetTarget(a,action);return;}
    Visual visual(*this);
    if(kind==FatalFirstFinalChildTask::kVtable){(void)DeadEffectTask::Process(a,visual);return;}
    if(kind==FatalFinishChildTask::kVtable){(void)FadeOffTask::Start(a,visual);return;}
    throw std::logic_error("foreign death child kind");
}
void CombatDeadTaskDomain::Impl::Tick(std::uint32_t a,float delta){if(TaskAt(a).vtable==FatalFinishChildTask::kVtable){Visual visual(*this);(void)FadeOffTask::UpdateAlpha(a,delta,visual);}}
CombatDeadTaskDomain::CombatDeadTaskDomain(ChapterCombatSystemOwner& s,CombatActorRegistry& a,
    CombatSkillExecution& e,CombatActorActionEvents& x,CombatActorStateQueries& q,
    CombatTaskQueue& t,ICombatDeathLifecycle& l,EffectPlayback* fx):impl_(std::make_unique<Impl>(s,a,e,x,q,t,l,fx)){t.BindDomain(*this);}
CombatDeadTaskDomain::~CombatDeadTaskDomain(){try{Close();}catch(...){std::terminate();}}
void CombatDeadTaskDomain::Close(){auto& p=*impl_;if(p.closed)return;
    if(!p.parents.empty() || !p.children.empty() || p.preparing)throw std::logic_error("Combat death domain still owns tasks");
    p.queue.UnbindDomain(*this);p.closed=true;}
std::uint32_t CombatDeadTaskDomain::Create(std::uint32_t actor,std::uint32_t cause){
    auto& p=*impl_;if(p.closed || !actor || !cause || !p.actors.Contains(actor) || !p.actors.Contains(cause) || actor>0x7ffffu || cause>0x7ffffu)throw std::invalid_argument("dead action participants");
    if(!p.CombatInactive() && !p.effects)throw std::logic_error("active Dead effects are not bound");
    auto& factory=static_cast<pal4::IWoundedDeathFactoryRuntime&>(p);
    return p.Adopt(pal4::CombatDeadActionFactory::Create(Impl::kActorBase+actor*Impl::kStride,Impl::kActorBase+cause*Impl::kStride,factory));
}
void CombatDeadTaskDomain::PublishTurnDeath(std::uint32_t actor,std::uint32_t task){
    auto& p=*impl_;
    if(!Owns(task) || p.Actor(p.memory.ReadDword(task+44u))!=actor ||
       p.Actor(p.memory.ReadDword(task+48u))!=actor)
        throw std::invalid_argument("foreign Combat turn death action");
    if(p.queue.Contains(task))throw std::logic_error("Combat turn death action already queued");
    try{(void)p.queue.Register(task);}
    catch(...){if(Owns(task) && !p.queue.Contains(task))Cancel(task);throw;}
}
void CombatDeadTaskDomain::AttachSuccessor(std::uint32_t dead,std::uint32_t next,pal4::INativeCombatTaskDomain& owner){
    auto& p=*impl_;auto& parent=p.ParentAt(dead);if(parent.prepared || parent.successor_owner || p.queue.Contains(dead) || !next || !owner.Owns(next) || p.memory.ReadDword(dead+36u))throw std::invalid_argument("dead successor binding");
    p.memory.WriteDword(dead+36u,next);parent.successor_owner=&owner;
}
std::uint32_t CombatDeadTaskDomain::CreateWoundedSuccessor(std::uint32_t parent,bool quick){
    if(impl_->closed)throw std::logic_error("Combat death domain is closed");
    if(!quick && !impl_->effects)throw std::logic_error("active Dead effects are not bound");
    auto& factory=static_cast<IWoundedDeathFactoryRuntime&>(*impl_);
    return impl_->Adopt(quick?QuickWoundedSequenceTask::CreateDeathTask(parent,factory):WoundedSequenceTask::CreateDeathTask(parent,factory));
}
std::uint32_t CombatDeadTaskDomain::CreateFendOffSuccessor(std::uint32_t parent,bool quick){
    if(impl_->closed)throw std::logic_error("Combat death domain is closed");
    if(!quick && !impl_->effects)throw std::logic_error("active Dead effects are not bound");
    auto& factory=static_cast<IFendOffDeathFactoryRuntime&>(*impl_);
    return impl_->Adopt(quick?QuickFendOffSequenceTask::CreateDeathTask(parent,factory):FendOffSequenceTask::CreateDeathTask(parent,factory));
}
std::uint32_t CombatDeadTaskDomain::CompleteFinalHit(std::uint32_t task){
    struct Runtime final:IFinalHitCompletionRuntime {
        Impl& p;explicit Runtime(Impl& owner):p(owner){}
        std::uint32_t ReadWord(std::uint32_t a)override{return p.memory.ReadDword(a);}
        void ActorVirtual172(std::uint32_t actor,std::uint32_t value)override{if(value!=3u)throw std::invalid_argument("FinalHit state");p.execution.ApplyDeathEvent(p.Actor(actor));}
        std::uint32_t ActorVirtual544(std::uint32_t actor,std::uint32_t cause)override{p.lifecycle.BecomeDead(p.Actor(actor),p.Actor(cause));return 0u;}
    } runtime(*impl_);
    return FinalHitSequenceTask::CreateNext(task,runtime);
}
void CombatDeadTaskDomain::ProcessDeadEffect(std::uint32_t task){Impl::Visual visual(*impl_);(void)DeadEffectTask::Process(task,visual);}
void CombatDeadTaskDomain::StartFade(std::uint32_t task){Impl::Visual visual(*impl_);(void)FadeOffTask::Start(task,visual);}
void CombatDeadTaskDomain::UpdateFade(std::uint32_t task,float delta){Impl::Visual visual(*impl_);(void)FadeOffTask::UpdateAlpha(task,delta,visual);}
bool CombatDeadTaskDomain::Owns(std::uint32_t a)const noexcept{return impl_->parents.contains(a);}
bool CombatDeadTaskDomain::Ready(std::uint32_t a)const{return impl_->ParentAt(a).image.container.ready!=0;}
bool CombatDeadTaskDomain::Enabled(std::uint32_t a)const{(void)impl_->ParentAt(a);return impl_->memory.ReadByte(a+40u)!=0;}
void CombatDeadTaskDomain::SetEnabled(std::uint32_t a,bool value){(void)impl_->ParentAt(a);impl_->memory.WriteByte(a+40u,value?1u:0u);}
std::uint32_t CombatDeadTaskDomain::Identity(std::uint32_t a)const{(void)impl_->ParentAt(a);return impl_->Actor(impl_->memory.ReadDword(a+44u));}
bool CombatDeadTaskDomain::Processed(std::uint32_t a)const{(void)impl_->ParentAt(a);return false;}
void CombatDeadTaskDomain::Prepare(std::uint32_t a){
    auto& p=impl_->ParentAt(a);if(p.prepared || impl_->preparing || (p.image.vtable!=QuickDeadSequenceTask::kVtable && p.image.vtable!=DeadSequenceTask::kVtable))throw std::logic_error("death task preparation state");
    impl_->preparing=a;struct Reset{Impl& p;~Reset(){p.preparing=0;}} reset{*impl_};
    if(p.image.vtable==QuickDeadSequenceTask::kVtable)QuickDeadSequenceTask::Start(a,*impl_);
    else DeadSequenceTask::Start(a,*impl_);
    p.prepared=true;
}
void CombatDeadTaskDomain::BeginWaiting(std::uint32_t a){auto& p=impl_->ParentAt(a);if(!p.prepared || p.waiting)throw std::logic_error("death task waiting state");(void)impl_->gom.BeginWaiting(p.image.container);p.waiting=true;}
void CombatDeadTaskDomain::Update(std::uint32_t a,float delta){auto& p=impl_->ParentAt(a);if(!p.waiting)throw std::logic_error("death task not waiting");(void)impl_->gom.Update(p.image.container,delta);}
void CombatDeadTaskDomain::Stop(std::uint32_t a){(void)impl_->ParentAt(a);}
std::uint32_t CombatDeadTaskDomain::ResultEvent(std::uint32_t a){auto& p=impl_->ParentAt(a);if(!p.waiting || !p.image.container.ready)throw std::logic_error("death task result unavailable");const auto next=impl_->memory.ReadDword(a+36u);p.successor_owner=nullptr;return next;}
void CombatDeadTaskDomain::Cancel(std::uint32_t a){impl_->Cancel(a);}
}
