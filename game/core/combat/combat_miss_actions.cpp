#include "core/combat/combat_miss_actions.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_event_dispatcher.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/effects/effect_playback.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_message_action_owner.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_reaction_owner.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_task_queue.h"
#include "media/audio/sound.h"
#include "core/characters/actor_manager_attack_events.h"
#include "core/characters/actor_direction_tasks.h"
#include "core/combat/combat_action_factory.h"
#include "core/combat/combat_action_task_operations.h"
#include "core/combat/combat_action_task_names.h"
#include "core/combat/combat_miss_sequence_task.h"
#include "core/combat/combat_fend_off_sequence_task.h"
#include "core/combat/combat_fatal_sequence_runtime.h"
#include "core/combat/combat_fatal_child_creation.h"
#include "core/combat/final_hit_task.h"
#include "core/combat/combat_actor_status.h"
#include "core/combat/combat_global_strings.h"
#include "core/effects/effect_handle.h"
#include "core/combat/combat_wounded_action_factory.h"
#include "core/combat/combat_wounded_sequence_start.h"
#include "core/combat/combat_wounded_sequence_task.h"
#include "core/combat/combat_result_child_tasks.h"
#include "core/tasks/gom_task_base.h"
#include "core/tasks/gom_task_container.h"
#include "core/combat/victory_action_child_task.h"
#include "core/combat/victory_action_task.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstddef>
#include <map>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::portable {
struct CombatMissActions::Impl final : IWoundedActionFactoryRuntime,IMissStartRuntime,IWoundedSequenceStartRuntime,IFendOffStartRuntime,
    ICombatResultChildRuntime,IWinActionChildCreationRuntime,IGomTaskBaseRuntime,
    IGomTaskContainerRuntime,ICombatActionTaskRuntime,IActorManagerAttackEventRuntime {
    struct Image {std::uint32_t vtable{};GomTaskContainerState container{};std::array<std::byte,32> tail{};};
    static_assert(sizeof(Image)==52);
    struct Parent {Image image;CombatActorRegistry::Lease source,target;std::vector<std::uint32_t> unlinked;bool prepared{},waiting{},final_complete{};};
    struct Child {GomTaskBaseState base;std::array<std::byte,156> tail{};};
    static_assert(sizeof(Child)==216);
    ChapterCombatSystemOwner& system;CombatActorRegistry& actors;CombatSkillSystemOwner& skills;
    CombatSkillExecution& execution;CombatReactionOwner& reaction;ICombatActorEventDispatcher& events;
    CombatTaskQueue& queue;ObjectMemory& memory;
    CombatActorStateQueries* states{};CombatActorActionEvents* action_events{};
    SoundServices* sound{};ICombatReactionDeathTasks* deaths{};
    CombatMessageActionOwner* messages{};ICombatFendOffServices* fend{};
    EffectPlayback* final_effects{};CombatActorEffectOwner* actor_effects{};
    bool closed{};
    std::map<std::uint32_t,bool> final_messages;
    std::map<std::uint32_t,bool> message_started;
    std::map<std::uint32_t,std::string> sound_texts;std::uint32_t next_sound{1};
    std::map<std::uint32_t,std::unique_ptr<Parent>> parents;
    std::map<std::uint32_t,std::unique_ptr<Child>> children;
    GomTaskBase base{*this};GomTaskContainer gom{*this,base};std::uint32_t preparing{};
    static constexpr std::uint32_t kActorBase=0x80000000u,kStride=0x1000u;
    Impl(ChapterCombatSystemOwner& s,CombatActorRegistry& a,CombatSkillSystemOwner& k,
         CombatSkillExecution& x,CombatReactionOwner& r,ICombatActorEventDispatcher& e,CombatTaskQueue& q)
        :system(s),actors(a),skills(k),execution(x),reaction(r),events(e),queue(q),memory(s.Memory()){}
    std::uint32_t Address(std::uint32_t id) const {
        if(!id || id>0x7ffffu || !actors.Contains(id))throw std::invalid_argument("Combat Miss actor");
        return kActorBase+id*kStride;
    }
    std::uint32_t Actor(std::uint32_t address) const {
        if(address<=kActorBase || (address-kActorBase)%kStride)throw std::invalid_argument("Combat Miss actor address");
        const auto id=(address-kActorBase)/kStride;(void)Address(id);return id;
    }
    Parent& ParentAt(std::uint32_t task) const {const auto i=parents.find(task);if(i==parents.end())throw std::out_of_range("foreign Combat Miss task");return *i->second;}
    Child& ChildAt(std::uint32_t task) const {const auto i=children.find(task);if(i==children.end())throw std::out_of_range("foreign Combat Miss child");return *i->second;}
    bool CombatInactive() override{return system.ReadByte(system.Token()+516u)!=0;}
    std::uint32_t Allocate(std::uint32_t n) override {
        if(n==52u){auto value=std::make_unique<Parent>();const auto address=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&value->image,1)));
            try{parents.emplace(address,std::move(value));}catch(...){memory.UnmapBorrowed(address);throw;}return address;}
        if(!CombatReactionChildSizeSupported(n))throw std::invalid_argument("unsupported Combat reaction allocation");
        auto value=std::make_unique<Child>();
        auto image=std::as_writable_bytes(std::span(value.get(),1)).first(n);
        const auto address=memory.MapBorrowedBytes(image);
        try{children.emplace(address,std::move(value));}catch(...){memory.UnmapBorrowed(address);throw;}return address;
    }
    void Free(std::uint32_t address) override {memory.UnmapBorrowed(address);if(parents.erase(address)+children.erase(address)!=1u)throw std::logic_error("foreign Combat Miss allocation");}
    void InitializeContainer(std::uint32_t c) override{(void)gom.Initialize(ParentAt(c-4u).image.container,0u);}
    void DestroyContainer(std::uint32_t c) override{(void)gom.Destroy(ParentAt(c-4u).image.container);}
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==0x8f960cu || address==0x8f9770u || address==0x8f96a8u || address==0x8f95d0u)return address;
        if(address>kActorBase && (address-kActorBase)%kStride==800u)
            return execution.Property(Actor(address-800u)).PropertyRoot();
        return memory.ReadDword(address);
    }
    std::uint8_t ReadByte(std::uint32_t address) override{return memory.ReadByte(address);}
    void WriteWord(std::uint32_t address,std::uint32_t value) override{memory.WriteDword(address,value);}
    void WriteByte(std::uint32_t address,std::uint8_t value) override{memory.WriteByte(address,value);}
    void SetNameErrorFlag(std::uint32_t,std::uint8_t flag) override{if(flag)throw std::invalid_argument("Combat Miss name flag");}
    bool AllocateName(std::uint32_t h,std::uint32_t n,std::uint8_t) override {const auto text=memory.Allocate(n+1u);memory.WriteDword(h+4u,text);memory.WriteDword(h+8u,n);memory.WriteDword(h+12u,n);return true;}
    void CopyName(std::uint32_t h,std::string_view name) override {const auto text=memory.ReadDword(h+4u);for(std::size_t i=0;i<name.size();++i)memory.WriteByte(text+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(name[i]));memory.WriteByte(text+static_cast<std::uint32_t>(name.size()),0);}
    void CleanupName(std::uint32_t h) override {const auto text=memory.ReadDword(h+4u);if(text)(void)memory.Free(text);memory.WriteDword(h+4u,0);}
    bool ActorInTerminalState(std::uint32_t actor) override{return states->IsUnavailable(Actor(actor));}
    std::uint32_t ActorActionKind(std::uint32_t actor) override{return states->SecondaryState(Actor(actor));}
    std::uint32_t ActorWord(std::uint32_t actor,std::uint32_t offset) override {
        const auto id=Actor(actor);
        if(offset==804u)return actors.Kind(id)==CombatActorKind::player?1u:2u;
        if(offset==1056u && actors.Kind(id)==CombatActorKind::monster){
            const auto* field=actors.Monster(id).BaseProperties().Find("EFF_FINAL_HIT");
            if(!field || !std::holds_alternative<std::string>(*field))throw std::logic_error("Combat Monster final hit text absent");
            const auto size=std::get<std::string>(*field).size();
            if(size>0xffffffffu)throw std::length_error("Combat Monster final hit text");
            return static_cast<std::uint32_t>(size);
        }
        throw std::invalid_argument("Combat Wounded actor field");
    }
    void InitializeModeName(std::uint32_t h,std::string_view name,std::uint8_t mode) override {(void)AllocateName(h,static_cast<std::uint32_t>(name.size()),mode);CopyName(h,name);}
    void SetExceptionMessage(std::uint32_t h,std::string_view name) override {(void)AllocateName(h,static_cast<std::uint32_t>(name.size()),1u);CopyName(h,name);}
    std::uint32_t ActorVirtual168(std::uint32_t actor) override{return states->SecondaryState(Actor(actor));}
    void CheckActorStateGroup(std::uint32_t actor) override{(void)states->IsUnavailable(Actor(actor));}
    void SetActorState(std::uint32_t actor,std::uint32_t value,std::uint32_t notify) override{action_events->SetState(Actor(actor),value,notify!=0u);}
    bool ActorCheckStateThree(std::uint32_t actor) override {
        struct Runtime final:ICombatActorStatusRuntime {
            Impl& p;explicit Runtime(Impl& value):p(value){}
            std::int32_t Query(std::uint32_t a,std::uint32_t slot) override {
                if(slot!=168u)throw std::invalid_argument("Combat reaction status slot");
                return std::bit_cast<std::int32_t>(p.states->SecondaryState(p.Actor(a)));
            }
            std::int32_t QueryIndexed(std::uint32_t,std::uint32_t,std::uint32_t) override {throw std::logic_error("unexpected reaction status query");}
            std::int32_t Set(std::uint32_t,std::uint32_t,std::int32_t) override {throw std::logic_error("unexpected reaction status write");}
        } runtime(*this);
        return CombatActorStatus::IsStateThree(actor,runtime);
    }
    void ActorVirtual396(std::uint32_t actor,std::uint32_t flag) override {fend->RefreshMotion(Actor(actor),flag);}
    WoundedSoundArgument ActorVirtual456(std::uint32_t actor,std::uint32_t mode) override {
        if(mode || !next_sound)throw std::invalid_argument("Combat Wounded sound selector");
        const auto id=Actor(actor);std::string name;
        if(actors.Kind(id)==CombatActorKind::player)name=actors.Player(id).RoleData().sounds[0];
        else {const auto* field=actors.Monster(id).BaseProperties().Find("SOUND_WOUNDED1");
            if(!field || !std::holds_alternative<std::string>(*field))throw std::logic_error("Combat Monster wounded sound absent");
            name=std::get<std::string>(*field);}
        const auto token=next_sound++;sound_texts.emplace(token,std::move(name));return {token,token};
    }
    void PlaySoundEffect(std::uint32_t token,std::uint32_t mode) override {
        if(mode!=1u)throw std::invalid_argument("Combat Wounded sound mode");
        const auto& name=sound_texts.at(token);
        if(!name.empty() && !CombatInactive())(void)sound->PlayEffectSample("gamedata\\PALSound\\"+name,true);
    }
    void ReleaseSoundText(std::uint32_t token,std::uint8_t flag) override {if(flag!=1u || sound_texts.erase(token)!=1u)throw std::invalid_argument("Combat Wounded sound ownership");}
    void ConstructBase(std::uint32_t a) override{(void)base.Construct(ChildAt(a).base);}
    void DestroyBase(std::uint32_t a) override{(void)base.Destroy(ChildAt(a).base);}
    void ConstructNameNode(std::uint32_t slot) override {EffectSystemHandleWords value{};EffectHandle::Reset(value);memory.WriteDword(slot,value.id);memory.WriteDword(slot+4u,value.system);}
    void ResetNameNode(std::uint32_t slot){ConstructNameNode(slot);}
    void DestroyEffectSlot(std::uint32_t slot) override {EffectSystemHandleWords value{};EffectHandle::Reset(value);memory.WriteDword(slot,value.id);memory.WriteDword(slot+4u,value.system);}
    void DestroyMessageBase(std::uint32_t a) override {CleanupName(a+64u);DestroyBase(a);}
    std::uint32_t AllocateMemory(std::uint32_t n) override{return memory.Allocate(n);}
    std::uint32_t FreeMemory(std::uint32_t a) override{return memory.Free(a);}
    void CopyCString(std::uint32_t a,const char* text,std::uint32_t n) override{for(std::uint32_t i=0;i<n;++i)memory.WriteByte(a+i,static_cast<std::uint8_t>(text[i]));}
    GomTaskBaseState& TaskAt(std::uint32_t a) override{return ChildAt(a).base;}
    void DeleteTask(std::uint32_t a,std::uint32_t) override {
        auto& c=ChildAt(a);const auto kind=c.base.vtable;
        if(kind==FatalMessageChildTask::kVtable){StopFinalMessage(a);CleanupName(a+60u);}
        else if(kind==FleeCandidateChildTask::kVtable)CleanupName(a+64u);
        else if(kind==WinActionThirdChildTask::kVtable){
            const auto i=message_started.find(a);if(i!=message_started.end()){if(i->second)messages->Release(a);message_started.erase(i);}
            CleanupName(a+64u);
        } else if(kind==MissMessageChildTask::kVtable)CleanupName(a+64u);
        (void)base.Destroy(c.base);Free(a);
    }
    bool IsWaitComplete(std::uint32_t a) override{return base.IsWaitComplete(TaskAt(a));}
    void BeginRun(std::uint32_t a) override {
        const auto kind=TaskAt(a).vtable;
        if(kind==FleeCandidateChildTask::kVtable){(void)CombatActionTaskOperations::SetTarget(a,*this);return;}
        if(kind==FatalMessageChildTask::kVtable){StartFinalMessage(a);return;}
        if(kind==FatalFirstFinalChildTask::kVtable){deaths->ProcessDeadEffect(a);return;}
        if(kind==FatalFinishChildTask::kVtable){deaths->StartFade(a);return;}
        if(kind==MissMessageChildTask::kVtable){(void)CombatActionTaskOperations::ProcessAction(a,*this);return;}
        if(kind==FendOffImpactChildTask::kVtable){reaction.ProcessFendOffImpact(Actor(memory.ReadDword(a+60u)),Actor(memory.ReadDword(a+64u)));return;}
        if(kind==WinActionThirdChildTask::kVtable){
            const auto address=memory.ReadDword(a+60u),id=Actor(address);
            message_started.emplace(a,false);
            (void)messages->Start(a,id,address,"z05",fend->MessageServices(a));message_started.at(a)=true;return;
        }
        if(kind==WinActionSecondChildTask::kVtable){reaction.PrepareAction(Actor(memory.ReadDword(a+60u)));return;}
        throw std::logic_error("unsupported Combat Miss child");
    }
    void Tick(std::uint32_t a,float delta) override{if(ChildAt(a).base.vtable==FatalFinishChildTask::kVtable)deaths->UpdateFade(a,delta);}
    bool IsDurationComplete(std::uint32_t a) override {
        if(TaskAt(a).vtable==FatalMessageChildTask::kVtable)return FinalMessageComplete(a);
        if(TaskAt(a).vtable==MissMessageChildTask::kVtable)return CombatActionTaskOperations::IsAnimationComplete(a,*this);
        if(TaskAt(a).vtable==WinActionThirdChildTask::kVtable)return messages->Complete(a);
        return GomTaskBase::IsDurationComplete(TaskAt(a));
    }
    void Finish(std::uint32_t a) override{if(TaskAt(a).vtable==FatalMessageChildTask::kVtable)StopFinalMessage(a);else if(TaskAt(a).vtable==WinActionThirdChildTask::kVtable){messages->Stop(a,0u);message_started.at(a)=false;}}
    std::uint32_t CreateChildTask(std::uint32_t factory) override {
        if(!preparing)throw std::logic_error("Combat Miss child outside preparation");
        const auto child=factory==MissMessageChildFactory::kVtable?MissMessageChildTask::Create(*this):
            factory==WinActionSecondChildFactory::kVtable?WinActionSecondChildTask::Create(*this):
            factory==FendOffImpactChildFactory::kVtable?FendOffImpactChildTask::Create(*this):
            factory==WinActionThirdChildFactory::kVtable?WinActionThirdChildTask::Create(*this):0u;
        if(!child)throw std::logic_error("unsupported Combat Miss child factory");
        try{ParentAt(preparing).unlinked.push_back(child);}catch(...){DeleteTask(child,1);throw;}return child;
    }
    std::uint32_t AddTaskAndInitialize(std::uint32_t c,std::uint32_t child,std::uint32_t text,const std::array<std::uint32_t,3>& timing) override {
        if(c!=preparing+4u || (text!=0x8f960cu && text!=0x8f9770u && text!=0x8f96a8u && text!=0x8f95d0u))throw std::invalid_argument("Combat reaction child configuration");
        auto& p=ParentAt(preparing);const auto i=std::find(p.unlinked.begin(),p.unlinked.end(),child);if(i==p.unlinked.end())throw std::logic_error("foreign Combat Miss child");
        const auto index=text==0x8f960cu?CombatActionTaskName::PlayAction:text==0x8f96a8u?CombatActionTaskName::FendOff:text==0x8f95d0u?CombatActionTaskName::ProcessMessage:CombatActionTaskName::ChangeToPrepare;
        const auto name=CombatActionTaskNames::kBindings[static_cast<std::size_t>(index)].text;
        const std::string label(name);
        const auto result=gom.AddTaskAndInitialize(p.image.container,c,TaskAt(child),child,label.c_str(),{timing[0],std::bit_cast<float>(timing[1]),std::bit_cast<float>(timing[2])});p.unlinked.erase(i);return result;
    }
    void AssignText(std::uint32_t h,std::uint32_t source,std::uint32_t start,std::uint32_t count) override {
        if((source!=0x8fa308u && source!=0x8fa31cu && source!=0x8fa32cu) || start || count!=0xffffffffu)throw std::invalid_argument("Combat reaction animation text");
        (void)AllocateName(h,3u,1u);CopyName(h,source==0x8fa308u?"z06":source==0x8fa31cu?CombatGlobalStrings::kWoundedAnimation:CombatGlobalStrings::kFendOffAnimation);
    }
    void ActorVirtual512(std::uint32_t source,std::uint32_t target) override{ActorManagerAttackEvents::AttackMissed(source,target,*this);}
    void Dispatch(std::string_view name,std::span<const std::uint32_t> payload,std::uint32_t mode) override {
        if(name!="ae_attack_missed" || mode!=1u || payload.size()!=2u)throw std::invalid_argument("Combat Miss event");
        (void)events.DispatchActorEvent(name,Actor(payload[0]-716u),Actor(payload[1]));
    }
    void InvokeProperty(std::uint32_t property,std::uint32_t slot,std::uint32_t actor,std::uint32_t target,std::uint32_t) override {
        if(slot!=64u)throw std::invalid_argument("Combat Miss property slot");
        const auto id=Actor(actor);auto& chain=execution.Property(id);
        if(property!=chain.PropertyRoot())throw std::invalid_argument("Combat Miss property identity");
        (void)chain.Forward64(id,std::array{chain.ActorImage(),target});
    }
    std::string ReadCString(std::uint32_t address) override {std::string s;for(std::uint32_t i=0;i<256u;++i){const auto c=memory.ReadByte(address+i);if(!c)return s;s.push_back(static_cast<char>(c));}throw std::length_error("Combat Miss action name");}
    std::uint32_t SkillSystem() override{return skills.SkillSystemAddress();}
    std::uint32_t GlobalSystem() override{throw std::logic_error("Combat Miss global system getter is unavailable");}
    void PrepareActionServices() override{(void)skills.SkillSystemAddress();}
    void SetActorTarget(std::uint32_t actor,std::uint32_t header,std::uint8_t mode) override{StartActorAction(actor,header,mode);}
    void StartActorAction(std::uint32_t actor,std::uint32_t header,std::uint32_t mode) override {
        if(mode)throw std::invalid_argument("Combat Miss animation mode");
        const auto id=Actor(actor);const auto name=ReadCString(memory.ReadDword(header+4u));
        if(actors.Kind(id)==CombatActorKind::player)actors.Player(id).Cache().PlayAction(name,0,[&]{(void)skills.SkillSystemAddress();});
        else if(actors.Monster(id).HasModelChild()) actors.Monster(id).ModelBinding().PlayAction(name,0,[&]{(void)skills.SkillSystemAddress();});
    }
    std::string GetAnimationName(std::uint32_t actor) override {
        const auto id=Actor(actor);
        if(actors.Kind(id)==CombatActorKind::player){auto& value=actors.Player(id);return value.HasModelChild()?std::string(value.Playback().Action()):std::string{};}
        auto& value=actors.Monster(id);return value.HasModelChild()?std::string(value.Playback().Action()):std::string{};
    }
    std::int32_t GetAnimationFlag(std::uint32_t actor) override {
        const auto id=Actor(actor);
        if(actors.Kind(id)==CombatActorKind::player){auto& value=actors.Player(id);return !value.HasModelChild() || value.Playback().Completed()?1:0;}
        auto& value=actors.Monster(id);return !value.HasModelChild() || value.Playback().Completed()?1:0;
    }
    int CompareInsensitive(std::string_view a,std::string_view b) override {if(a.size()!=b.size())return 1;for(std::size_t i=0;i<a.size();++i)if(std::tolower(static_cast<unsigned char>(a[i]))!=std::tolower(static_cast<unsigned char>(b[i])))return 1;return 0;}
    struct Fatal;struct FinalMessage;
    void StartFinalMessage(std::uint32_t);
    bool FinalMessageComplete(std::uint32_t);
    void StopFinalMessage(std::uint32_t);
    void FinalEffectFinished(EffectPlayback::Handle);
};

struct CombatMissActions::Impl::Fatal final:IFatalSequenceRuntime,IFatalChildCreationRuntime {
    Impl& p;std::uint32_t text{};
    explicit Fatal(Impl& owner):p(owner){}
    ~Fatal(){if(text)(void)p.memory.Free(text);}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==0x8f9620u || a==0x8f9734u || a==0x8f9748u || a==0x8f975cu)return a;
        if(a>kActorBase && (a-kActorBase)%kStride==804u)return p.ActorWord(a-804u,804u);
        if(a>kActorBase && (a-kActorBase)%kStride==1056u)return p.ActorWord(a-1056u,1056u);
        if(a>kActorBase && (a-kActorBase)%kStride==1052u){
            const auto id=p.Actor(a-1052u);const auto* field=p.actors.Monster(id).BaseProperties().Find("EFF_FINAL_HIT");
            if(!field || !std::holds_alternative<std::string>(*field))throw std::logic_error("FinalHit text absent");
            const auto& name=std::get<std::string>(*field);if(text)(void)p.memory.Free(text);
            text=p.memory.Allocate(static_cast<std::uint32_t>(name.size()+1u));
            for(std::size_t i=0;i<name.size();++i)p.memory.WriteByte(text+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(name[i]));
            p.memory.WriteByte(text+static_cast<std::uint32_t>(name.size()),0u);return text;
        }
        return p.ReadWord(a);
    }
    void WriteWord(std::uint32_t a,std::uint32_t v)override{p.WriteWord(a,v);}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{p.WriteByte(a,v);}
    void SetActorState(std::uint32_t a,std::uint32_t state,std::uint32_t mode)override{p.SetActorState(a,state,mode);}
    std::uint32_t Allocate(std::uint32_t n)override{return p.Allocate(n);}
    void Free(std::uint32_t a)override{p.Free(a);}
    void ConstructBase(std::uint32_t a)override{p.ConstructBase(a);}
    void DestroyBase(std::uint32_t a)override{p.DestroyBase(a);}
    void ConstructNameNode(std::uint32_t a)override{p.ConstructNameNode(a);}
    void ResetNameNode(std::uint32_t a)override{p.ResetNameNode(a);}
    std::uint32_t CreateChildTask(std::uint32_t factory)override{
        const auto child=factory==0x845d34u?FleeCandidateChildTask::Create(p):factory==0x845df0u?FatalMessageChildTask::Create(*this):factory==0x845de4u?FatalFirstFinalChildTask::Create(*this):factory==0x845de8u?FatalFinishChildTask::Create(*this):0u;
        if(!child)throw std::logic_error("unsupported FinalHit child factory");
        try{p.ParentAt(p.preparing).unlinked.push_back(child);}catch(...){p.DeleteTask(child,1u);throw;}return child;
    }
    void AddTaskAndInitialize(std::uint32_t c,std::uint32_t child,std::uint32_t name,const std::array<std::uint32_t,3>& timing)override{
        if(c!=p.preparing+4u)throw std::logic_error("foreign FinalHit container");
        const char* label=name==0x8f9620u?"ChangeActionTask":name==0x8f9734u?"FinalHitTask":name==0x8f9748u?"DeadEffectTask":name==0x8f975cu?"FadeOffTask":nullptr;
        if(!label)throw std::logic_error("unknown FinalHit child name");
        auto& parent=p.ParentAt(p.preparing);auto i=std::find(parent.unlinked.begin(),parent.unlinked.end(),child);
        if(i==parent.unlinked.end())throw std::logic_error("foreign FinalHit child");
        (void)p.gom.AddTaskAndInitialize(parent.image.container,c,p.TaskAt(child),child,label,{timing[0],std::bit_cast<float>(timing[1]),std::bit_cast<float>(timing[2])});parent.unlinked.erase(i);
    }
    std::uint32_t EventDataByIndex(std::uint32_t)override{throw std::logic_error("FinalHit has no event child");}
    void AssignText(std::uint32_t header,std::uint32_t source)override{if(source!=0x8fa3a0u)throw std::logic_error("unknown FinalHit action");(void)p.AllocateName(header,3u,1u);p.CopyName(header,"z01");}
    void SetMessage(std::uint32_t header,std::uint32_t source)override{const auto value=p.ReadCString(source);(void)p.AllocateName(header,static_cast<std::uint32_t>(value.size()),1u);p.CopyName(header,value);}
};

struct CombatMissActions::Impl::FinalMessage final:IFinalHitTaskRuntime {
    Impl& p;std::string value;
    explicit FinalMessage(Impl& owner):p(owner){}
    std::uint32_t ReadWord(std::uint32_t a)override{return p.memory.ReadDword(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{p.memory.WriteDword(a,v);}
    std::uint8_t ReadByte(std::uint32_t a)override{return p.memory.ReadByte(a);}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{p.memory.WriteByte(a,v);}
    std::string_view ReadText(std::uint32_t a)override{value=p.ReadCString(ReadWord(a));if(value.size()!=ReadWord(a+4u))throw std::logic_error("FinalHit effect text length mismatch");return value;}
    std::uint32_t CombatSystem()override{return p.system.Token();}
    std::uint32_t CombatCamera(std::uint32_t a)override{if(a!=p.system.Token())throw std::invalid_argument("FinalHit combat system");return p.final_effects->GroupToken();}
    DeadEffectHandle CreateEffect(std::uint32_t group,std::string_view name,std::uint32_t position,std::uint32_t mode,std::uint32_t flags)override{
        if(group!=p.final_effects->GroupToken() || position!=FinalHitTask::kEffectPosition || mode!=1u || flags)throw std::invalid_argument("FinalHit effect arguments");
        const auto h=p.final_effects->CreateUnpausedAt(name,{0,1,1},1,false);return {h.id,h.system};
    }
    void ResetTemporaryEffect(DeadEffectHandle& h)override{h={0xffffffffu,0u};}
    void ResetOwnedEffect(std::uint32_t a)override{WriteWord(a,0xffffffffu);WriteWord(a+4u,0u);}
    std::uint32_t CreateText(std::string_view text)override{if(text!="T1")throw std::logic_error("FinalHit target name");return 1u;}
    void ReleaseText(std::uint32_t token)override{if(token!=1u)throw std::logic_error("FinalHit target text");}
    EffectPlayback::Handle Handle(std::uint32_t a){return {ReadWord(a),ReadWord(a+4u)};}
    void SetProperties(std::uint32_t a,std::uint32_t token,std::uint32_t source)override{
        if(token!=1u || !source)throw std::invalid_argument("FinalHit target facet");
        const auto h=Handle(a);
        if(p.final_effects->Contains(h))p.actor_effects->BindLiveTarget(p.Actor(source-724u),h.id,h.system);
    }
    std::uint32_t ChildPosition(std::uint32_t a)override{(void)p.Actor(a);return a;}
    void UpdatePosition(std::uint32_t a,std::uint32_t actor,std::uint8_t mode)override{
        if(mode)throw std::invalid_argument("FinalHit position mode");
        const auto h=Handle(a);if(!p.final_effects->Contains(h))return;
        const auto id=p.Actor(actor);Point3 position{};position.fill(std::numeric_limits<float>::max());
        if(p.actors.Kind(id)==CombatActorKind::player){auto& cache=p.actors.Player(id).Cache();if(cache.Active())position=cache.Current().position;}
        else {auto& model=p.actors.Monster(id).ModelBinding();if(model.Attached())position=model.View().position;}
        p.final_effects->SetPosition(h,position);
    }
    void FinalizeEffect(std::uint32_t a)override{const auto h=Handle(a);if(p.final_effects->Contains(h))(void)p.final_effects->BeginWaiting(h);}
    bool NeedsUpdate(std::uint32_t a)override{return p.final_effects->Contains(Handle(a));}
    void Free(std::uint32_t)override{throw std::logic_error("FinalHit text is owned by GOM");}
    std::uint32_t DestroyBase(std::uint32_t)override{throw std::logic_error("FinalHit base is owned by GOM");}
};
void CombatMissActions::Impl::StartFinalMessage(std::uint32_t task){
    if(!final_effects || !actor_effects || !final_messages.emplace(task,true).second)throw std::logic_error("FinalHit message already active or unbound");
    try{FinalMessage runtime(*this);(void)FinalHitTask::ProcessEffect(task,runtime);}catch(...){final_messages.erase(task);throw;}
}
bool CombatMissActions::Impl::FinalMessageComplete(std::uint32_t task){if(!final_messages.contains(task))throw std::logic_error("FinalHit message inactive");FinalMessage runtime(*this);return FinalHitTask::CheckStatus(task,runtime)!=0;}
void CombatMissActions::Impl::StopFinalMessage(std::uint32_t task){if(final_messages.erase(task)){FinalMessage runtime(*this);runtime.ResetOwnedEffect(task+80u);}}
void CombatMissActions::Impl::FinalEffectFinished(EffectPlayback::Handle h){
    std::array<std::uint32_t,2> words{h.id,h.system};const auto event=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(words)));
    struct Unmap{ObjectMemory& memory;std::uint32_t event;~Unmap(){memory.UnmapBorrowed(event);}} unmap{memory,event};
    std::vector<std::uint32_t> tasks;for(const auto& [task,active]:final_messages)if(active)tasks.push_back(task);
    FinalMessage runtime(*this);for(const auto task:tasks)if(final_messages.contains(task))(void)FinalHitTask::HandleEvent(task,event,runtime);
}

CombatMissActions::CombatMissActions(ChapterCombatSystemOwner& s,CombatActorRegistry& a,
    CombatSkillSystemOwner& k,CombatSkillExecution& x,CombatReactionOwner& r,
    ICombatActorEventDispatcher& e,CombatTaskQueue& q)
    :impl_(std::make_unique<Impl>(s,a,k,x,r,e,q)){q.BindDomain(*this);}
bool CombatMissActions::IsWounded(std::uint32_t task) const {
    if (!Owns(task)) return false;
    const auto kind=impl_->ParentAt(task).image.vtable;
    return kind==WoundedSequenceTask::kVtable || kind==QuickWoundedSequenceTask::kVtable;
}
CombatMissActions::~CombatMissActions(){try{Close();}catch(...){std::terminate();}}
void CombatMissActions::Close(){
    auto& p=*impl_;if(p.closed)return;
    if(!p.parents.empty() || !p.children.empty() || !p.sound_texts.empty() || !p.message_started.empty() || !p.final_messages.empty())
        throw std::logic_error("Combat reaction domain still owns tasks");
    p.queue.UnbindDomain(*this);
    if(p.final_effects)p.final_effects->UnbindFinishListener(&p);
    p.final_effects=nullptr;p.actor_effects=nullptr;p.closed=true;
}
void CombatMissActions::BindWounded(CombatActorStateQueries& states,CombatActorActionEvents& actions,
    SoundServices& sound,ICombatReactionDeathTasks& deaths){
    auto& p=*impl_;if(p.closed || p.sound || (p.states && p.states!=&states) || (p.action_events && p.action_events!=&actions) ||
        (p.deaths && p.deaths!=&deaths) || !p.parents.empty() || !p.children.empty() || p.queue.Count())
        throw std::logic_error("Combat Wounded binding requires an idle unbound domain");
    p.states=&states;p.action_events=&actions;p.sound=&sound;p.deaths=&deaths;
}
void CombatMissActions::BindFendOff(CombatActorStateQueries& states,CombatActorActionEvents& actions,
    ICombatReactionDeathTasks& deaths,CombatMessageActionOwner& messages,ICombatFendOffServices& services){
    auto& p=*impl_;if(p.closed || p.fend || (p.states && p.states!=&states) || (p.action_events && p.action_events!=&actions) ||
        (p.deaths && p.deaths!=&deaths) || !p.parents.empty() || !p.children.empty() || p.queue.Count())
        throw std::logic_error("Combat FendOff binding requires an idle unbound domain");
    p.states=&states;p.action_events=&actions;p.deaths=&deaths;p.messages=&messages;p.fend=&services;
}
void CombatMissActions::BindFinalHit(EffectPlayback& effects,CombatActorEffectOwner& actors){
    auto& p=*impl_;if(p.closed || p.final_effects || !p.parents.empty() || !p.children.empty() || p.queue.Count())throw std::logic_error("FinalHit binding requires an idle domain");
    effects.BindFinishListener(&p,[owner=&p](auto h,auto){owner->FinalEffectFinished(h);});
    p.final_effects=&effects;p.actor_effects=&actors;
}
std::uint8_t CombatMissActions::Register(std::uint32_t source,std::uint32_t target){
    auto& p=*impl_;if(p.closed)throw std::logic_error("Combat reaction domain is closed");auto source_lease=p.actors.Retain(source);auto target_lease=p.actors.Retain(target);
    const auto task=CombatMissActionFactory::Create(p.Address(source),p.Address(target),p);
    if(!task)return 0u;
    try{auto& owner=p.ParentAt(task);owner.source=std::move(source_lease);owner.target=std::move(target_lease);return static_cast<std::uint8_t>(p.queue.Register(task));}
    catch(...){if(Owns(task))Cancel(task);throw;}
}
std::uint8_t CombatMissActions::RegisterMiss(std::uint32_t source,std::uint32_t target){return Register(source,target);}
std::uint32_t CombatMissActions::CreateWounded(std::uint32_t target,std::uint32_t source){
    auto& p=*impl_;if(p.closed || !p.states || !p.action_events || !p.sound || !p.deaths)throw std::logic_error("Combat Wounded services are not bound");
    auto target_lease=p.actors.Retain(target);auto source_lease=p.actors.Retain(source);
    const auto task=CombatWoundedActionFactory::Create(p.Address(target),p.Address(source),p);
    if(!task)return 0u;
    try{auto& owner=p.ParentAt(task);
        if(owner.image.vtable==FinalHitSequenceTask::kVtable && (!p.final_effects || !p.actor_effects))throw std::logic_error("Combat FinalHit services are not bound");
        owner.source=std::move(source_lease);owner.target=std::move(target_lease);return task;}
    catch(...){if(Owns(task))Cancel(task);throw;}
}
std::uint8_t CombatMissActions::RegisterWounded(std::uint32_t target,std::uint32_t source){
    const auto task=CreateWounded(target,source);if(!task)return 0u;
    try{return static_cast<std::uint8_t>(impl_->queue.Register(task));}
    catch(...){if(Owns(task))Cancel(task);throw;}
}
std::uint8_t CombatMissActions::RegisterFendOff(std::uint32_t source,std::uint32_t target){
    auto& p=*impl_;if(p.closed || !p.states || !p.action_events || !p.deaths || !p.messages || !p.fend)
        throw std::logic_error("Combat FendOff services are not bound");
    auto source_lease=p.actors.Retain(source);auto target_lease=p.actors.Retain(target);
    const auto task=CombatFendOffActionFactory::Create(p.Address(source),p.Address(target),p);
    if(!task)return 0u;
    try{auto& owner=p.ParentAt(task);owner.source=std::move(source_lease);owner.target=std::move(target_lease);return static_cast<std::uint8_t>(p.queue.Register(task));}
    catch(...){if(Owns(task))Cancel(task);throw;}
}
bool CombatMissActions::Owns(std::uint32_t task) const noexcept{return impl_->parents.contains(task);}
bool CombatMissActions::Ready(std::uint32_t task) const{return impl_->ParentAt(task).image.container.ready!=0u;}
bool CombatMissActions::Enabled(std::uint32_t task) const{(void)impl_->ParentAt(task);return impl_->memory.ReadByte(task+40u)!=0u;}
void CombatMissActions::SetEnabled(std::uint32_t task,bool enabled){(void)impl_->ParentAt(task);impl_->memory.WriteByte(task+40u,enabled?1u:0u);}
std::uint32_t CombatMissActions::Identity(std::uint32_t task) const{
    const auto& parent=impl_->ParentAt(task);
    const auto wounded=parent.image.vtable==WoundedSequenceTask::kVtable || parent.image.vtable==FinalHitSequenceTask::kVtable;
    return impl_->Actor(impl_->memory.ReadDword(task+(wounded?44u:48u)));
}
bool CombatMissActions::Processed(std::uint32_t task) const{return impl_->ParentAt(task).image.vtable==FinalHitSequenceTask::kVtable;}
void CombatMissActions::Prepare(std::uint32_t task){
    auto& p=*impl_;auto& parent=p.ParentAt(task);if(parent.prepared || p.preparing)throw std::logic_error("Combat Miss preparation reentered");
    p.preparing=task;struct Reset{std::uint32_t& value;~Reset(){value=0;}} reset{p.preparing};
    if(parent.image.vtable==MissSequenceTask::kVtable)(void)MissSequenceTask::Start(task,p);
    else if(parent.image.vtable==WoundedSequenceTask::kVtable)(void)WoundedSequenceTask::Start(task,p);
    else if(parent.image.vtable==FendOffSequenceTask::kVtable)(void)FendOffSequenceTask::Start(task,p);
    else if(parent.image.vtable==FinalHitSequenceTask::kVtable){Impl::Fatal runtime(p);FinalHitSequenceTask::Start(task,runtime);}
    else if(parent.image.vtable!=QuickMissSequenceTask::kVtable && parent.image.vtable!=QuickWoundedSequenceTask::kVtable && parent.image.vtable!=QuickFendOffSequenceTask::kVtable)
        throw std::logic_error("unsupported Combat reaction task");
    parent.prepared=true;
}
void CombatMissActions::BeginWaiting(std::uint32_t task){auto& p=*impl_;auto& parent=p.ParentAt(task);if(!parent.prepared || parent.waiting)throw std::logic_error("Combat Miss waiting state");(void)p.gom.BeginWaiting(parent.image.container);parent.waiting=true;}
void CombatMissActions::Update(std::uint32_t task,float delta){auto& p=*impl_;auto& parent=p.ParentAt(task);if(!parent.waiting)throw std::logic_error("Combat Miss task is not waiting");(void)p.gom.Update(parent.image.container,delta);}
void CombatMissActions::Stop(std::uint32_t task){
    auto& p=*impl_;auto& parent=p.ParentAt(task);
    if(parent.image.vtable!=FinalHitSequenceTask::kVtable)return;
    if(!parent.waiting || !parent.image.container.ready || parent.final_complete)throw std::logic_error("FinalHit stop requires completed children");
    (void)p.deaths->CompleteFinalHit(task);parent.final_complete=true;
}
std::uint32_t CombatMissActions::ResultEvent(std::uint32_t task){
    auto& p=*impl_;const auto& parent=p.ParentAt(task);const auto kind=parent.image.vtable;
    if(kind==WoundedSequenceTask::kVtable || kind==QuickWoundedSequenceTask::kVtable){
        if(!parent.waiting || !parent.image.container.ready)
            throw std::logic_error("Combat Wounded result requires completed children");
        const bool quick=kind==QuickWoundedSequenceTask::kVtable;
        return p.deaths->CreateWoundedSuccessor(task,quick);
    }
    if(kind==FendOffSequenceTask::kVtable || kind==QuickFendOffSequenceTask::kVtable){
        if(!parent.waiting || !parent.image.container.ready)
            throw std::logic_error("Combat FendOff result requires completed children");
        return p.deaths->CreateFendOffSuccessor(task,kind==QuickFendOffSequenceTask::kVtable);
    }
    if(kind==FinalHitSequenceTask::kVtable){
        if(!parent.waiting || !parent.image.container.ready || !parent.final_complete)throw std::logic_error("FinalHit result requires completed stop");
        return p.memory.ReadDword(task+36u);
    }
    return p.memory.ReadDword(task+36u);
}
void CombatMissActions::Cancel(std::uint32_t task){auto& p=*impl_;auto& parent=p.ParentAt(task);for(const auto child:parent.unlinked)p.DeleteTask(child,1u);parent.unlinked.clear();(void)p.gom.Destroy(parent.image.container);p.CleanupName(task+20u);p.Free(task);}
}
