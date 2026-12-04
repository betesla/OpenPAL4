#include "core/combat/combat_win_actions.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_message_action_owner.h"
#include "core/combat/combat_miss_actions.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_reaction_owner.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_task_queue.h"
#include "core/objects/object_memory.h"
#include "core/characters/actor_direction_tasks.h"
#include "core/combat/check_protect_children.h"
#include "core/combat/check_protect_task.h"
#include "core/combat/combat_action_factory.h"
#include "core/combat/combat_action_task_names.h"
#include "core/tasks/gom_task_base.h"
#include "core/tasks/gom_task_container.h"
#include "core/base/random_number_generator.h"
#include "core/combat/victory_action_child_task.h"
#include "core/combat/victory_action_task.h"
#include "core/tasks/level_up_action_task.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::portable {
struct CombatWinActions::Impl final:pal4::ICombatLevelUpActionFactoryRuntime,pal4::IWinActionRuntime,pal4::ILevelUpActionRuntime,
    pal4::ICheckProtectChildRuntime,pal4::IWinActionChildCreationRuntime,
    pal4::ITranslateActorTaskRuntime,pal4::IActorPrepareStateRuntime,
    pal4::IGomTaskBaseRuntime,pal4::IGomTaskContainerRuntime {
    struct Image{std::uint32_t vtable{};pal4::GomTaskContainerState container{};std::array<std::byte,28> tail{};};
    static_assert(sizeof(Image)==48u);
    struct Parent{Image image;CombatActorRegistry::Lease actor;std::vector<std::uint32_t> unlinked;bool prepared{},waiting{},result{};};
    struct Child{pal4::GomTaskBaseState base;std::array<std::byte,156> tail{};};
    static_assert(sizeof(Child)==216u);
    CombatWinActions& owner;ChapterCombatSystemOwner& system;CombatActorRegistry& actors;CombatSkillSystemOwner& skills;
    CombatReactionOwner& reaction;CombatMessageActionOwner& messages;ICombatFendOffServices& services;CombatTaskQueue& queue;
    CombatActorActionEvents& action_events;
    Position position;RestoreModel restore;ObjectMemory& memory;
    std::map<std::uint32_t,std::unique_ptr<Parent>> parents;std::map<std::uint32_t,std::unique_ptr<Child>> children;
    std::map<std::uint32_t,bool> message_started;pal4::GomTaskBase base{*this};pal4::GomTaskContainer gom{*this,base};
    std::uint32_t preparing{};bool closed{};
    static constexpr std::uint32_t actor_base=0x80000000u,stride=0x1000u;
    Impl(CombatWinActions& o,ChapterCombatSystemOwner& s,CombatActorRegistry& a,CombatSkillSystemOwner& k,CombatReactionOwner& r,
        CombatMessageActionOwner& m,ICombatFendOffServices& v,CombatTaskQueue& q,CombatActorActionEvents& events,Position p,RestoreModel reset)
        :owner(o),system(s),actors(a),skills(k),reaction(r),messages(m),services(v),queue(q),action_events(events),position(std::move(p)),restore(std::move(reset)),memory(s.Memory()){
        if(!position || !restore)throw std::invalid_argument("Win requires actual formation and model restore services");
    }
    std::uint32_t Address(std::uint32_t id)const{if(!id || id>0x7ffffu || actors.Kind(id)!=CombatActorKind::player)throw std::invalid_argument("Win Player identity");return actor_base+id*stride;}
    std::uint32_t Actor(std::uint32_t a)const{if(a<=actor_base || (a-actor_base)%stride)throw std::invalid_argument("Win actor address");const auto id=(a-actor_base)/stride;(void)Address(id);return id;}
    Parent& ParentAt(std::uint32_t a)const{const auto it=parents.find(a);if(it==parents.end())throw std::out_of_range("foreign Win parent");return *it->second;}
    Child& ChildAt(std::uint32_t a)const{const auto it=children.find(a);if(it==children.end())throw std::out_of_range("foreign Win child");return *it->second;}
    bool CombatInactive()override{return system.ReadByte(system.Token()+516u)!=0u;}
    std::uint32_t Allocate(std::uint32_t n)override{
        if(n==48u){auto p=std::make_unique<Parent>();const auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&p->image,1)));try{parents.emplace(a,std::move(p));}catch(...){memory.UnmapBorrowed(a);throw;}return a;}
        if(!preparing || (n!=76u && n!=64u && n!=216u))throw std::invalid_argument("unsupported Win child allocation");
        auto c=std::make_unique<Child>();const auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(c.get(),1)));try{children.emplace(a,std::move(c));ParentAt(preparing).unlinked.push_back(a);}catch(...){children.erase(a);memory.UnmapBorrowed(a);throw;}return a;
    }
    void Free(std::uint32_t a)override{if(preparing){auto& pending=ParentAt(preparing).unlinked;std::erase(pending,a);}memory.UnmapBorrowed(a);if(children.erase(a)+parents.erase(a)!=1u)throw std::invalid_argument("foreign Win allocation");}
    void InitializeContainer(std::uint32_t c)override{(void)gom.Initialize(ParentAt(c-4u).image.container,0u);}
    void DestroyContainer(std::uint32_t c)override{(void)gom.Destroy(ParentAt(c-4u).image.container);}
    std::uint32_t ReadWord(std::uint32_t a)override{for(const auto& n:pal4::CombatActionTaskNames::kBindings)if(a==n.buffer+4u)return a;if(a==0x8f95d0u || a==0x8f9798u || a==0x8f9770u)return 0u;if(a>actor_base && (a-actor_base)%stride==828u)return actors.Player(Actor(a-828u)).FacetState();return memory.ReadDword(a);}
    std::uint8_t ReadByte(std::uint32_t a)override{return memory.ReadByte(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{memory.WriteByte(a,v);}
    void SetNameErrorFlag(std::uint32_t,std::uint8_t f)override{if(f>1u)throw std::invalid_argument("Win name flag");}
    bool AllocateName(std::uint32_t h,std::uint32_t n,std::uint8_t)override{const auto p=memory.Allocate(n+1u);memory.WriteDword(h+4u,p);memory.WriteDword(h+8u,n);memory.WriteDword(h+12u,n);return true;}
    void CopyName(std::uint32_t h,std::string_view name)override{const auto p=memory.ReadDword(h+4u);for(std::size_t i=0;i<name.size();++i)memory.WriteByte(p+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(name[i]));memory.WriteByte(p+static_cast<std::uint32_t>(name.size()),0u);}
    void CleanupName(std::uint32_t h)override{const auto p=memory.ReadDword(h+4u);if(p)(void)memory.Free(p);memory.WriteDword(h+4u,0u);}
    void SetTextErrorFlag(std::uint32_t,std::uint8_t)override{throw std::logic_error("Win uses owned victory text");}
    bool AllocateText(std::uint32_t,std::uint32_t,std::uint8_t)override{throw std::logic_error("Win uses owned victory text");}
    void CopyText(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Win uses owned victory text");}
    std::uint8_t EraseText(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Win uses owned victory text");}
    std::uint8_t AssignVictoryText(std::uint32_t child,std::uint32_t header)override{
        if(header!=0x8fa2d8u && header!=0x8fa2c8u)throw std::invalid_argument("Win victory text identity");
        const std::string_view text=header==0x8fa2d8u?"z14":"z15";(void)AllocateName(child+64u,3u,1u);CopyName(child+64u,text);return 3u;
    }
    void SetActorState(std::uint32_t a,std::uint32_t state,std::uint32_t enabled)override{if(state!=7u || enabled!=1u)throw std::invalid_argument("LevelUp state arguments");action_events.SetState(Actor(a),state,true);}
    std::uint8_t AssignLevelUpText(std::uint32_t child)override{(void)AllocateName(child+64u,3u,1u);CopyName(child+64u,"z16");return 3u;}
    void FreeText(std::uint32_t)override{throw std::logic_error("LevelUp uses owned action text");}
    void DetachText(std::uint32_t)override{throw std::logic_error("LevelUp uses owned action text");}
    void MoveTextBytes(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("LevelUp uses owned action text");}
    void SetTextSize(std::uint32_t,std::uint32_t)override{throw std::logic_error("LevelUp uses owned action text");}
    std::uint8_t DetachTextAndReturn(std::uint32_t)override{throw std::logic_error("LevelUp uses owned action text");}
    std::uint32_t AllocateMemory(std::uint32_t n)override{return memory.Allocate(n);}
    std::uint32_t FreeMemory(std::uint32_t a)override{return memory.Free(a);}
    void CopyCString(std::uint32_t a,const char* s,std::uint32_t n)override{for(std::uint32_t i=0;i<n;++i)memory.WriteByte(a+i,static_cast<std::uint8_t>(s[i]));}
    pal4::GomTaskBaseState& TaskAt(std::uint32_t a)override{return ChildAt(a).base;}
    void ConstructBase(std::uint32_t a)override{(void)base.Construct(TaskAt(a));}
    void DestroyBase(std::uint32_t a)override{(void)base.Destroy(TaskAt(a));}
    void ConstructNameNode(std::uint32_t a)override{memory.WriteDword(a,0xffffffffu);memory.WriteDword(a+4u,0u);}
    void DestroyEffectSlot(std::uint32_t a)override{if(memory.ReadDword(a+4u) || memory.ReadDword(a+12u))throw std::logic_error("live Win effect slot");}
    void DestroyMessageBase(std::uint32_t a)override{for(unsigned i=5;i>0;--i)DestroyEffectSlot(a+96u+24u*(i-1u));CleanupName(a+64u);DestroyBase(a);}
    void DeleteTask(std::uint32_t a,std::uint32_t flags)override{
        if(flags!=1u)throw std::invalid_argument("Win child deletion flags");
        if(TaskAt(a).vtable==pal4::WinActionThirdChildTask::kVtable){const auto it=message_started.find(a);if(it!=message_started.end()){if(it->second)messages.Stop(a,0u);message_started.erase(it);}DestroyMessageBase(a);}
        else DestroyBase(a);
        Free(a);
    }
    bool IsWaitComplete(std::uint32_t a)override{return base.IsWaitComplete(TaskAt(a));}
    void BeginRun(std::uint32_t a)override{
        const auto kind=TaskAt(a).vtable;
        if(kind==pal4::CheckProtectPositionTask::kVtable){(void)pal4::TranslateActorTask::Process(a,*this);return;}
        if(kind==pal4::WinActionSecondChildTask::kVtable){(void)pal4::ChangeToPrepareActionTask::Process(a,*this);return;}
        if(kind==pal4::WinActionThirdChildTask::kVtable){const auto actor=Actor(memory.ReadDword(a+60u));const auto ptr=memory.ReadDword(a+68u),len=memory.ReadDword(a+72u);std::string text;text.reserve(len);for(std::uint32_t i=0;i<len;++i)text.push_back(static_cast<char>(memory.ReadByte(ptr+i)));
            message_started.emplace(a,false);try{(void)messages.Start(a,actor,Address(actor),text,services.MessageServices(a));message_started.at(a)=true;}catch(...){message_started.erase(a);throw;}return;}
        throw std::logic_error("unsupported Win child");
    }
    void Tick(std::uint32_t,float)override{}
    bool IsDurationComplete(std::uint32_t a)override{if(TaskAt(a).vtable==pal4::WinActionThirdChildTask::kVtable)return messages.Complete(a);return pal4::GomTaskBase::IsDurationComplete(TaskAt(a));}
    void Finish(std::uint32_t a)override{if(TaskAt(a).vtable==pal4::WinActionThirdChildTask::kVtable){messages.Stop(a,0u);message_started.at(a)=false;}}
    void SetPosition(std::uint32_t actor,std::uint32_t pos,std::uint32_t mode)override{
        if(mode)throw std::invalid_argument("Win position mode");
        actors.Player(Actor(actor)).Cache().CurrentSceneModel().SetPosition({std::bit_cast<float>(memory.ReadDword(pos)),std::bit_cast<float>(memory.ReadDword(pos+4u)),std::bit_cast<float>(memory.ReadDword(pos+8u))});
    }
    void SetPrepareState(std::uint32_t actor,std::uint32_t state)override{if(state!=1u)throw std::invalid_argument("Win preparation state");reaction.PrepareAction(Actor(actor));}
    void RestoreRequestedModel(std::uint32_t a)override{restore(Actor(a));}
    std::array<std::uint32_t,3> ActorPosition(std::uint32_t a)override{const auto p=position(Actor(a));return {std::bit_cast<std::uint32_t>(p[0]),std::bit_cast<std::uint32_t>(p[1]),std::bit_cast<std::uint32_t>(p[2])};}
    std::uint32_t CreateChildTask(std::uint32_t factory)override{
        if(factory==pal4::CheckProtectSubtaskFactory::kPositionVtable)return pal4::CheckProtectPositionTask::Create(*this);
        if(factory==pal4::WinActionSecondChildFactory::kVtable)return pal4::WinActionSecondChildTask::Create(*this);
        if(factory==pal4::WinActionThirdChildFactory::kVtable)return pal4::WinActionThirdChildTask::Create(*this);
        throw std::invalid_argument("foreign Win child factory");
    }
    void AddTaskAndInitialize(std::uint32_t c,std::uint32_t a,std::uint32_t text,const std::array<std::uint32_t,3>& timing)override{
        if(!preparing || c!=preparing+4u)throw std::invalid_argument("Win container");
        auto& p=ParentAt(preparing);const auto it=std::find(p.unlinked.begin(),p.unlinked.end(),a);if(it==p.unlinked.end())throw std::invalid_argument("foreign Win unlinked child");
        std::string name;for(const auto& n:pal4::CombatActionTaskNames::kBindings)if(text==n.buffer+4u)name=std::string(n.text);if(name.empty() && text!=0x841964u)throw std::invalid_argument("Win child name");
        (void)gom.AddTaskAndInitialize(p.image.container,c,TaskAt(a),a,name.c_str(),{timing[0],std::bit_cast<float>(timing[1]),std::bit_cast<float>(timing[2])});p.unlinked.erase(it);
    }
    std::uint32_t RandomNumber()override{return skills.Random().Next();}
    void Cancel(std::uint32_t a){auto& p=ParentAt(a);for(const auto child:p.unlinked)DeleteTask(child,1u);p.unlinked.clear();(void)gom.Destroy(p.image.container);CleanupName(a+20u);memory.UnmapBorrowed(a);parents.erase(a);}
};
CombatWinActions::CombatWinActions(ChapterCombatSystemOwner& s,CombatActorRegistry& a,CombatSkillSystemOwner& k,CombatReactionOwner& r,CombatMessageActionOwner& m,ICombatFendOffServices& v,CombatTaskQueue& q,CombatActorActionEvents& events,Position p,RestoreModel reset)
    :impl_(std::make_unique<Impl>(*this,s,a,k,r,m,v,q,events,std::move(p),std::move(reset))){q.BindDomain(*this);}
CombatWinActions::~CombatWinActions(){try{Close();}catch(...){std::terminate();}}
void CombatWinActions::Close(){auto& p=*impl_;if(p.closed)return;if(!p.parents.empty() || !p.children.empty() || !p.message_started.empty())throw std::logic_error("Win tasks still live");p.queue.UnbindDomain(*this);p.closed=true;}
std::uint32_t CombatWinActions::Create(std::uint32_t actor){auto& p=*impl_;if(p.closed)throw std::logic_error("Win domain closed");auto lease=p.actors.Retain(actor);const auto a=pal4::CombatWinActionFactory::Create(p.Address(actor),p);if(!a)return 0u;try{p.ParentAt(a).actor=std::move(lease);return a;}catch(...){p.Cancel(a);throw;}}
std::uint32_t CombatWinActions::CreateLevelUp(std::uint32_t actor){auto& p=*impl_;if(p.closed)throw std::logic_error("Win domain closed");auto lease=p.actors.Retain(actor);const auto a=pal4::CombatLevelUpActionFactory::Create(p.Address(actor),p);if(!a)return 0u;try{p.ParentAt(a).actor=std::move(lease);return a;}catch(...){p.Cancel(a);throw;}}
void CombatWinActions::Discard(std::uint32_t task){auto& p=*impl_;if(p.ParentAt(task).prepared || p.queue.Contains(task))throw std::logic_error("Win task already published");p.Cancel(task);}
bool CombatWinActions::Owns(std::uint32_t a)const noexcept{return impl_->parents.contains(a);}
bool CombatWinActions::Ready(std::uint32_t a)const{return impl_->ParentAt(a).image.container.ready!=0u;}
bool CombatWinActions::Enabled(std::uint32_t a)const{(void)impl_->ParentAt(a);return impl_->memory.ReadByte(a+40u)!=0u;}
void CombatWinActions::SetEnabled(std::uint32_t a,bool enabled){(void)impl_->ParentAt(a);impl_->memory.WriteByte(a+40u,enabled?1u:0u);}
std::uint32_t CombatWinActions::Identity(std::uint32_t a)const{(void)impl_->ParentAt(a);return impl_->Actor(impl_->memory.ReadDword(a+44u));}
bool CombatWinActions::Processed(std::uint32_t a)const{(void)impl_->ParentAt(a);return false;}
void CombatWinActions::Prepare(std::uint32_t a){auto& p=*impl_;auto& parent=p.ParentAt(a);if(parent.prepared || p.preparing)throw std::logic_error("Win preparation state");p.preparing=a;struct Guard{Impl& p;~Guard(){p.preparing=0u;}} guard{p};if(p.memory.ReadDword(a)==pal4::WinActionTask::kVtable)(void)pal4::WinActionTask::Start(a,p);else if(p.memory.ReadDword(a)==pal4::LevelUpActionTask::kVtable)(void)pal4::LevelUpActionTask::Start(a,p);else throw std::logic_error("foreign result task type");parent.prepared=true;}
void CombatWinActions::BeginWaiting(std::uint32_t a){auto& p=*impl_;auto& parent=p.ParentAt(a);if(!parent.prepared || parent.waiting)throw std::logic_error("Win waiting state");(void)p.gom.BeginWaiting(parent.image.container);parent.waiting=true;}
void CombatWinActions::Update(std::uint32_t a,float delta){auto& p=*impl_;auto& parent=p.ParentAt(a);if(!parent.waiting)throw std::logic_error("Win task is not waiting");(void)p.gom.Update(parent.image.container,delta);}
void CombatWinActions::Stop(std::uint32_t a){auto& parent=impl_->ParentAt(a);if(!parent.waiting || !parent.image.container.ready)throw std::logic_error("Win task is not complete");}
std::uint32_t CombatWinActions::ResultEvent(std::uint32_t a){auto& p=*impl_;auto& parent=p.ParentAt(a);if(!parent.waiting || !parent.image.container.ready || parent.result)throw std::logic_error("Win result unavailable");parent.result=true;return p.memory.ReadDword(a+36u);}
void CombatWinActions::Cancel(std::uint32_t a){impl_->Cancel(a);}
}
