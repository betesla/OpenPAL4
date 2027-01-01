#include "core/combat/combat_magic_actions.h"
#include "core/combat/magic_rules.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_cast_magic_effect.h"
#include "core/combat/combat_magic_actor_events.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_normal_attack_probability.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_skill_execution.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_magic_action_child.h"
#include "core/combat/combat_magic_record_image.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_task_queue.h"
#include "core/objects/object_memory.h"
#include "core/combat/original_combat_data.h"
#include "core/compat/rw_math_compat.h"
#include "core/characters/actor_direction_tasks.h"
#include "core/characters/actor_manager_combat_animation_lookup.h"
#include "core/characters/actor_manager_player_forwarders.h"
#include "core/combat/cast_magic_sequence_task.h"
#include "core/combat/cast_magic_task.h"
#include "core/combat/quick_cast_magic_sequence_task.h"
#include "core/combat/combat_action_factory.h"
#include "core/combat/combat_action_task_names.h"
#include "core/combat/combat_end_action_task.h"
#include "core/combat/combat_global_strings.h"
#include "core/tasks/gom_task_base.h"
#include "core/tasks/gom_task_container.h"
#include "core/combat/magic_action_task.h"
#include "core/combat/native_combat_fixed_position.h"
#include "core/tasks/run_task.h"
#include "core/combat/start_attack_task.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <map>
#include <span>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
namespace {
std::uint32_t Number(const OriginalCombatRecord& row,std::string_view name){const auto* v=row.Find(name);if(!v || !std::holds_alternative<std::uint32_t>(*v))throw std::invalid_argument("Magic numeric field "+std::string(name));return std::get<std::uint32_t>(*v);}
std::string Text(const OriginalCombatRecord& row,std::string_view name){const auto* v=row.Find(name);if(!v || !std::holds_alternative<std::string>(*v))throw std::invalid_argument("Magic text field "+std::string(name));return std::get<std::string>(*v);}
}
struct CombatMagicActions::Impl final:pal4::ICombatActionFactoryRuntime,pal4::ICastMagicSequenceRuntime,
    pal4::ICastMagicCompletionRuntime,pal4::IFaceTaskCreationRuntime,pal4::IMagicActionCreationRuntime,
    pal4::IActorManagerCombatAnimationLookupRuntime,pal4::IGomTaskBaseRuntime,pal4::IGomTaskContainerRuntime,
    pal4::IQuickCastMagicSequenceRuntime,pal4::ICastMagicCreationRuntime {
    struct Image{std::uint32_t vtable{};pal4::GomTaskContainerState container{};std::array<std::byte,36> tail{};};
    static_assert(sizeof(Image)==56u);
    struct Child{pal4::GomTaskBaseState base;std::array<std::byte,196> prefix{};pal4::GomTaskBaseState embedded;std::array<std::byte,20> tail{};};
    static_assert(sizeof(Child)==336u && offsetof(Child,embedded)==256u);
    struct QuickChild{pal4::GomTaskBaseState base;std::array<std::uint32_t,4> arguments{};};
    static_assert(sizeof(QuickChild)==pal4::CastMagicTask::kSize);
    struct Parent{Image image;CombatActorRegistry::Lease source,target;std::shared_ptr<CombatMagicRecordImage> record;std::unique_ptr<OriginalCombatRecord> quote;const OriginalCombatRecord* row{};std::vector<std::uint32_t> unlinked;bool prepared{},waiting{},result{};};
    CombatMagicActionDependencies d;ObjectMemory& memory;std::map<std::uint32_t,std::unique_ptr<Parent>> parents;
    std::map<std::uint32_t,std::unique_ptr<Child>> children;std::map<std::uint32_t,std::unique_ptr<CombatMagicActionChild>> actions;
    std::map<std::uint32_t,std::unique_ptr<QuickChild>> quick_children;
    pal4::GomTaskBase base{*this};pal4::GomTaskContainer gom{*this,base};std::uint32_t preparing{};bool closed{};std::string text_buffer;
    static constexpr std::uint32_t actor_base=0x80000000u,stride=0x1000u;
    explicit Impl(CombatMagicActionDependencies value):d(std::move(value)),memory(d.common.system.Memory()){
        if(!d.common.refresh_motion || !d.common.create_dead || !d.common.register_task)throw std::invalid_argument("Magic needs live actor and death services");
    }
    std::uint32_t Address(std::uint32_t id)const{if(!id || id>0x7ffffu || !d.common.actors.Contains(id))throw std::invalid_argument("Magic actor");return actor_base+id*stride;}
    std::uint32_t Id(std::uint32_t a)const{if(a<=actor_base || (a-actor_base)%stride)throw std::invalid_argument("Magic actor address");const auto id=(a-actor_base)/stride;(void)d.common.actors.Kind(id);return id;}
    Parent& ParentAt(std::uint32_t a)const{const auto it=parents.find(a);if(it==parents.end())throw std::out_of_range("foreign Magic parent");return *it->second;}
    Child& ChildAt(std::uint32_t a)const{const auto it=children.find(a);if(it==children.end())throw std::out_of_range("foreign Magic child");return *it->second;}
    bool HasModel(std::uint32_t id){return d.common.actors.Kind(id)==CombatActorKind::player?d.common.actors.Player(id).HasModelChild():d.common.actors.Monster(id).HasModelChild();}
    ICombatSceneModel& Model(std::uint32_t id){return d.common.actors.Kind(id)==CombatActorKind::player?d.common.actors.Player(id).Cache().CurrentSceneModel():d.common.actors.Monster(id).ModelBinding().SceneModel();}
    bool CombatInactive()override{return d.common.system.ReadByte(d.common.system.Token()+516u)!=0u;}
    std::uint32_t Allocate(std::uint32_t n)override{
        if(n==56u || n==48u){auto p=std::make_unique<Parent>();const auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&p->image,1)));try{parents.emplace(a,std::move(p));}catch(...){memory.UnmapBorrowed(a);throw;}return a;}
        if(preparing && n==pal4::CastMagicTask::kSize){
            auto child=std::make_unique<QuickChild>();
            const auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(child.get(),1)));
            try{quick_children.emplace(a,std::move(child));ParentAt(preparing).unlinked.push_back(a);}
            catch(...){quick_children.erase(a);memory.UnmapBorrowed(a);throw;}
            return a;
        }
        if(!preparing || (n!=pal4::FaceTask::kSize && n!=pal4::MagicActionTask::kSize))throw std::invalid_argument("unsupported Magic child allocation");
        auto p=std::make_unique<Child>();const auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(p.get(),1)));try{children.emplace(a,std::move(p));ParentAt(preparing).unlinked.push_back(a);}catch(...){children.erase(a);memory.UnmapBorrowed(a);throw;}return a;
    }
    void Free(std::uint32_t a)override{if(preparing){auto& pending=ParentAt(preparing).unlinked;std::erase(pending,a);}memory.UnmapBorrowed(a);if(children.erase(a)+quick_children.erase(a)+parents.erase(a)!=1u)throw std::invalid_argument("foreign Magic allocation");}
    void InitializeContainer(std::uint32_t a)override{(void)gom.Initialize(ParentAt(a-4u).image.container,0u);}
    void DestroyContainer(std::uint32_t a)override{(void)gom.Destroy(ParentAt(a-4u).image.container);}
    std::uint32_t ReadWord(std::uint32_t a)override{if(a==0x8f9720u)return 0u;for(const auto& n:pal4::CombatActionTaskNames::kBindings)if(a==n.buffer+4u)return a;if(a>actor_base && (a-actor_base)%stride==804u)return d.common.actors.Kind(Id(a-804u))==CombatActorKind::player?1u:2u;if(a>actor_base && (a-actor_base)%stride==808u)return HasModel(Id(a-808u))?a-808u+0x800u:0u;return memory.ReadDword(a);}
    std::uint8_t ReadByte(std::uint32_t a)override{return memory.ReadByte(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{memory.WriteByte(a,v);}
    float ReadFloat(std::uint32_t a)override{return std::bit_cast<float>(memory.ReadDword(a));}
    void SetNameErrorFlag(std::uint32_t,std::uint8_t f)override{if(f>1u)throw std::invalid_argument("Magic name mode");}
    bool AllocateName(std::uint32_t h,std::uint32_t n,std::uint8_t)override{const auto t=memory.Allocate(n+1u);memory.WriteDword(h+4u,t);memory.WriteDword(h+8u,n);memory.WriteDword(h+12u,n);return true;}
    void CopyName(std::uint32_t h,std::string_view name)override{const auto t=memory.ReadDword(h+4u);for(std::size_t i=0;i<name.size();++i)memory.WriteByte(t+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(name[i]));memory.WriteByte(t+static_cast<std::uint32_t>(name.size()),0u);}
    void CleanupName(std::uint32_t h)override{const auto t=memory.ReadDword(h+4u);if(t)(void)memory.Free(t);memory.WriteDword(h+4u,0u);}
    void SetTextErrorFlag(std::uint32_t h,std::uint8_t flag)override{if(flag>1u)throw std::invalid_argument("Magic text mode");if(flag)CleanupName(h);}
    bool AllocateText(std::uint32_t h,std::uint32_t n,std::uint8_t f)override{return AllocateName(h,n,f);}
    void CopyText(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Magic uses host text assignment");}
    void DetachText(std::uint32_t)override{throw std::logic_error("Magic uses host text assignment");}
    void MoveTextBytes(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Magic uses host text assignment");}
    void SetTextSize(std::uint32_t h,std::uint32_t n)override{memory.WriteDword(h+8u,n);}
    std::uint8_t EraseText(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Magic uses host text assignment");}
    bool TryAssignHostText(std::uint32_t h,std::uint32_t source)override{const auto text=ReadText(source);(void)AllocateName(h,static_cast<std::uint32_t>(text.size()),1u);CopyName(h,text);return true;}
    std::uint32_t AllocateMemory(std::uint32_t n)override{return memory.Allocate(n);}
    std::uint32_t FreeMemory(std::uint32_t a)override{return memory.Free(a);}
    void CopyCString(std::uint32_t a,const char* s,std::uint32_t n)override{for(std::uint32_t i=0;i<n;++i)memory.WriteByte(a+i,static_cast<std::uint8_t>(s[i]));}
    pal4::GomTaskBaseState& TaskAt(std::uint32_t a)override{if(const auto it=quick_children.find(a);it!=quick_children.end())return it->second->base;if(const auto it=children.find(a);it!=children.end())return it->second->base;if(a>=256u){const auto it=children.find(a-256u);if(it!=children.end())return it->second->embedded;}throw std::out_of_range("foreign Magic GOM child");}
    void ConstructBase(std::uint32_t a)override{(void)base.Construct(TaskAt(a));}
    void ConstructNameNode(std::uint32_t a)override{memory.WriteDword(a,0xffffffffu);memory.WriteDword(a+4u,0u);}
    void DestroyEffectSlot(std::uint32_t a)override{if(memory.ReadDword(a+4u) || memory.ReadDword(a+12u))throw std::logic_error("live Magic effect slot");}
    void DestroyCombatBase(std::uint32_t a)override{(void)base.Destroy(TaskAt(a));}
    void DestroyBase(std::uint32_t a)override{DestroyCombatBase(a);}
    void DestroyMessageBase(std::uint32_t a)override{for(unsigned i=5;i>0;--i)DestroyEffectSlot(a+96u+24u*(i-1u));CleanupName(a+64u);DestroyCombatBase(a);}
    void DestroyEmbeddedBase(std::uint32_t a)override{(void)base.Destroy(TaskAt(a));}
    void DeleteTask(std::uint32_t a,std::uint32_t flags)override{if(flags!=1u)throw std::invalid_argument("Magic child deletion flags");if(TaskAt(a).vtable==pal4::MagicActionTask::kVtable){if(const auto it=actions.find(a);it!=actions.end()){it->second->Stop();actions.erase(it);}DestroyEmbeddedBase(a+256u);DestroyMessageBase(a);}else DestroyCombatBase(a);Free(a);}
    bool IsWaitComplete(std::uint32_t a)override{return base.IsWaitComplete(TaskAt(a));}
    const std::vector<std::uint32_t>& SameStage(std::uint32_t actor)const{
        return d.common.actors.Kind(actor)==CombatActorKind::player?d.stage.PlayerStage():d.stage.Stage();
    }
    void RunQuick(std::uint32_t child){
        auto& parent=ParentAt(memory.ReadDword(child+56u)-4u);
        const auto record=memory.ReadDword(child+68u);
        if(!parent.row || !parent.record || record!=parent.record->Address())
            throw std::logic_error("Quick Magic child lost its original record");
        const auto source=Id(memory.ReadDword(child+60u)),target=Id(memory.ReadDword(child+64u));
        CombatCastMagicServices services;
        services.notify_cast=[this,record](auto a,auto,auto t){d.magic_events.Cast(a,t,record);};
        services.change_stat=[this](auto a,auto field,auto delta){
            if(d.common.actors.Kind(a)==CombatActorKind::player)
                return d.common.actors.Player(a).AddCurrentStat(field,delta);
            auto& monster=d.common.actors.Monster(a);
            return monster.SetCurrentStat(field,std::bit_cast<std::int32_t>(
                std::bit_cast<std::uint32_t>(monster.CurrentStat(field))+std::bit_cast<std::uint32_t>(delta)));
        };
        services.formula=[this](auto index){return d.formulas.FloatAt(static_cast<std::int32_t>(index));};
        services.same_stage=[this](auto actor){return SameStage(actor);};
        services.eligible=[this](auto actor){return d.common.state_queries.SecondaryState(actor)!=3u;};
        services.allows_magic=[this](auto actor){return d.common.skills.Property(actor).AllowsDamage(3);};
        services.check_dodge=[this](auto a,auto b,float extra){return d.probability.CheckDodge(a,b,extra);};
        services.actor_call=[this](auto actor,auto slot,auto first,auto second)->int{
            if(slot==512u)d.magic_events.Missed(actor,first);
            else if(slot==488u)d.magic_events.Received(actor,first);
            else if(slot==264u){
                d.common.skills.TriggerSkillForTarget(actor,first,second);
                if(d.common.observe_impact)d.common.observe_impact(actor,first,second);
            }else if(slot==260u)d.common.skills.ProcessActorSkillBatch(actor,first,second);
            else if(slot==396u)d.common.refresh_motion(actor,first);
            else throw std::invalid_argument("unsupported Quick Magic actor callback");
            return 0;
        };
        CombatCastMagicEffect effect(d.common.actors,std::move(services));
        effect.Begin(CombatCastMagicRecord::FromOriginal(*parent.row),source,target);
        effect.BindEmbedded(child,record,memory);
        effect.ProcessQuick();
        effect.Close();
    }
    class QuickCompletion final:public pal4::IQuickCastMagicCompletionRuntime {
        Impl& owner;pal4::INativeCombatTaskDomain& domain;
        const std::vector<std::uint32_t>* actors{};std::size_t cursor{};
        std::uint32_t dead{},next{};
    public:
        QuickCompletion(Impl& owner,pal4::INativeCombatTaskDomain& domain):owner(owner),domain(domain){}
        ~QuickCompletion(){if(dead)owner.d.common.cancel_dead(dead);if(next)owner.Cancel(next);}
        std::uint32_t Transfer(std::uint32_t result){if(result==dead)dead=0u;if(result==next)next=0u;return result;}
        std::uint32_t ReadWord(std::uint32_t a)override{return owner.ReadWord(a);}
        void WriteWord(std::uint32_t a,std::uint32_t value)override{
            if(!dead || a!=dead+36u || next!=value)throw std::logic_error("foreign Quick Magic death successor");
            owner.d.common.attach_dead(dead,next,domain);next=0u;
        }
        bool CombatActive()override{return owner.CombatActive();}
        bool SourceStateThree(std::uint32_t actor)override{return owner.SourceStateThree(actor);}
        std::uint32_t ProcessDead(std::uint32_t a,std::uint32_t b)override{
            dead=owner.ProcessDead(a,b);if(!dead)throw std::bad_alloc();return dead;
        }
        std::uint32_t EndAction(std::uint32_t actor)override{
            next=owner.EndAction(actor);if(!next)throw std::bad_alloc();return next;
        }
        std::uint32_t OpenTargetIterator(std::uint32_t target)override{
            if(actors)throw std::logic_error("Quick Magic target stage already borrowed");
            actors=&owner.SameStage(owner.Id(target));cursor=0u;return 1u;
        }
        bool IteratorAtEnd(std::uint32_t token)override{
            if(!actors || token!=1u)throw std::invalid_argument("foreign Quick Magic stage iterator");
            return cursor>=actors->size();
        }
        std::uint32_t IteratorCurrent(std::uint32_t token)override{
            if(IteratorAtEnd(token))throw std::out_of_range("Quick Magic stage iterator exhausted");
            return owner.Address(actors->at(cursor));
        }
        void IteratorNext(std::uint32_t token)override{
            if(!actors || token!=1u)throw std::invalid_argument("foreign Quick Magic stage iterator");
            ++cursor;
        }
        void DestroyIterator(std::uint32_t token,std::uint32_t flags)override{
            if(!actors || token!=1u || flags!=1u)throw std::invalid_argument("foreign Quick Magic stage iterator");
            actors=nullptr;
        }
        bool IsActorReady(std::uint32_t actor)override{return owner.d.common.state.ReadyForAction(owner.Id(actor));}
        void NotifyUnreadyActor(std::uint32_t actor,std::uint32_t source)override{
            owner.d.notify_unready(owner.Id(actor),owner.Id(source));
        }
    };
    void BeginRun(std::uint32_t a)override{
        if(TaskAt(a).vtable==pal4::FaceTask::kVtable){(void)pal4::FaceTask::Process(a,*this);return;}
        if(TaskAt(a).vtable==pal4::CastMagicTask::kVtable){RunQuick(a);return;}
        if(TaskAt(a).vtable!=pal4::MagicActionTask::kVtable)throw std::logic_error("unsupported Magic GOM child");
        auto& p=ParentAt(memory.ReadDword(a+56u)-4u);if(!p.row || !p.record)throw std::logic_error("Magic child lost its record");
        auto runtime=std::make_unique<CombatMagicActionChild>(memory,d.common.actors,d.common.skill_system,d.common.skills,d.magic_events,d.common.player_events,d.common.monster_events,d.common.state,d.common.reactions,d.common.attachments,d.common.motion,d.common.effects,d.common.messages,d.common.effect_messages,d.common.router,d.probability,d.stage,d.formulas,d.common.frame_scale,a,p.record->Address(),CombatCastMagicRecord::FromOriginal(*p.row),Id(memory.ReadDword(a+316u)),Id(memory.ReadDword(a+320u)),std::string(ReadText(a+64u)),Text(*p.row,"TARGET_EF"),Text(*p.row,"TARGET_BIND"),d.common.reset_player_model,d.common.observe_impact);
        auto [it,inserted]=actions.emplace(a,std::move(runtime));if(!inserted)throw std::logic_error("Magic child already active");try{it->second->Start();}catch(...){actions.erase(it);throw;}
    }
    void Tick(std::uint32_t a,float)override{if(TaskAt(a).vtable==pal4::MagicActionTask::kVtable){auto& action=*actions.at(a);action.Tick();action.SyncAttachments();}}
    bool IsDurationComplete(std::uint32_t a)override{return TaskAt(a).vtable==pal4::MagicActionTask::kVtable?actions.at(a)->Complete():pal4::GomTaskBase::IsDurationComplete(TaskAt(a));}
    void Finish(std::uint32_t a)override{if(TaskAt(a).vtable==pal4::MagicActionTask::kVtable){actions.at(a)->Stop();actions.erase(a);}}
    std::array<float,3> ActorChildPosition(std::uint32_t a)override{return Model(Id(a)).View().position;}
    std::array<float,3> ActorTargetPosition(std::uint32_t a)override{return pal4::NativeCombatFixedPosition(d.common.actors.Kind(Id(a))==CombatActorKind::player);}
    void NotifySource(std::uint32_t a)override{d.common.actions.StartAction(Id(a));}
    std::uint32_t MagicMode(std::uint32_t r)override{return memory.ReadDword(r+80u);}
    std::uint32_t CreateChildTask(std::uint32_t factory)override{if(factory==pal4::StartAttackApproachFactory::kPrimaryVtable)return pal4::FaceTask::Create(*this);if(factory==pal4::CastMagicChildFactory::kVtable)return pal4::MagicActionTask::Create(*this);if(factory==pal4::QuickCastMagicChildFactory::kVtable)return pal4::CastMagicTask::Create(*this);throw std::logic_error("unsupported Magic child factory");}
    void AddTaskAndInitialize(std::uint32_t c,std::uint32_t a,std::uint32_t text,const std::array<std::uint32_t,3>& timing)override{if(!preparing || c!=preparing+4u)throw std::invalid_argument("Magic child container");auto& p=ParentAt(preparing);const auto it=std::find(p.unlinked.begin(),p.unlinked.end(),a);if(it==p.unlinked.end())throw std::invalid_argument("foreign unlinked Magic child");std::string name;for(const auto& n:pal4::CombatActionTaskNames::kBindings)if(text==n.buffer+4u)name=std::string(n.text);if(name.empty() && text!=0x841964u)throw std::invalid_argument("Magic child name");(void)gom.AddTaskAndInitialize(p.image.container,c,TaskAt(a),a,name.c_str(),{timing[0],std::bit_cast<float>(timing[1]),std::bit_cast<float>(timing[2])});p.unlinked.erase(it);}
    struct SetTargetRuntime final:pal4::IRunTaskRuntime {Impl& p;explicit SetTargetRuntime(Impl& v):p(v){}void ConstructBase(std::uint32_t)override{throw std::logic_error("unexpected run creation");}std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}void WriteWord(std::uint32_t a,std::uint32_t v)override{p.WriteWord(a,v);}float ReadFloat(std::uint32_t)override{throw std::logic_error("unexpected run float");}void WriteFloat(std::uint32_t,float)override{throw std::logic_error("unexpected run float");}pal4::RunTaskPosition ChildPosition(std::uint32_t)override{throw std::logic_error("unexpected run position");}double CalculateMagnitude(const pal4::RunTaskPosition&)override{throw std::logic_error("unexpected run magnitude");}void Normalize(pal4::RunTaskPosition&)override{throw std::logic_error("unexpected run normalization");}void NotifyRun(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected run action");}int SetChildPosition(std::uint32_t,const pal4::RunTaskPosition&,std::uint32_t)override{throw std::logic_error("unexpected run position");}};
    void SetApproachTaskTarget(std::uint32_t a,std::uint32_t actor,const std::array<float,3>& pos)override{const auto temp=memory.Allocate(12u);struct Guard{ObjectMemory& m;std::uint32_t a;~Guard(){(void)m.Free(a);}} guard{memory,temp};for(unsigned i=0;i<3;++i)memory.WriteDword(temp+4u*i,std::bit_cast<std::uint32_t>(pos[i]));SetTargetRuntime runtime(*this);(void)pal4::RunTask::SetTarget(a,actor,temp,runtime);}
    std::uint32_t ActorCastText(std::uint32_t actor,std::uint32_t r)override{return d.common.actors.Kind(Id(actor))==CombatActorKind::player?pal4::ActorManagerPlayerForwarders::SharedTextRecord(r):pal4::ActorManagerCombatAnimationLookup::FromPrimaryName(actor,r,*this);}
    std::string_view ReadText(std::uint32_t h)override{if(h==pal4::ActorManagerPlayerForwarders::SharedTextRecord(0u))return pal4::CombatGlobalStrings::kMagicCastAnimation;if(h==pal4::ActorManagerCombatAnimationLookup::kMissingAnimation)return pal4::CombatGlobalStrings::kPhysicalAttackAnimation;const auto a=memory.ReadDword(h+4u),n=memory.ReadDword(h+8u);text_buffer.clear();text_buffer.reserve(n);for(std::uint32_t i=0;i<n;++i)text_buffer.push_back(static_cast<char>(memory.ReadByte(a+i)));return text_buffer;}
    bool FindAnimation(std::uint32_t child,std::string_view name)override{if(!child)return false;if(child<0x800u)throw std::invalid_argument("Magic animation child");const auto& clips=Model(Id(child-0x800u)).View().actor.clips;return std::any_of(clips.begin(),clips.end(),[&](const auto& clip){const auto full=clip.name+".anm";return full.size()==name.size() && std::equal(full.begin(),full.end(),name.begin(),[](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);});});}
    pal4::ActorDirectionVector ChildPosition(std::uint32_t a)override{const auto v=ActorChildPosition(a);return {v[0],v[1],v[2]};}
    void Normalize(pal4::ActorDirectionVector& v)override{std::array<float,3> x{v.x,v.y,v.z};(void)rw_math::Normalize(x,x);v={x[0],x[1],x[2]};}
    double AngleRadians(float v)override{return std::acos(static_cast<double>(v));}
    void SetPosition(std::uint32_t a,std::uint32_t pos,std::uint32_t mode)override{if(mode)throw std::invalid_argument("Magic Face position mode");Model(Id(a)).SetPosition({ReadFloat(pos),ReadFloat(pos+4u),ReadFloat(pos+8u)});}
    void SetFacing(std::uint32_t a,const pal4::ActorDirectionVector& v,std::uint32_t mode)override{if(mode)throw std::invalid_argument("Magic Face rotation mode");Model(Id(a)).SetRotationDegrees({v.x,v.y,v.z});}
    void SetPrepareState(std::uint32_t,std::uint32_t)override{throw std::logic_error("Magic Face cannot set preparation state");}
    bool CombatActive()override{const auto state=d.common.system.ReadWord(d.common.system.Token()+508u);return state>=2u && state<=5u;}
    bool SourceStateThree(std::uint32_t a)override{return d.common.state_queries.SecondaryState(Id(a))==3u;}
    void NotifyDefeatedSource(std::uint32_t a)override{d.common.actions.EndAction(Id(a),d.common.refresh_motion);}
    std::uint32_t ProcessDead(std::uint32_t a,std::uint32_t b)override{return d.common.create_dead(Id(a),Id(b));}
    std::uint32_t EndAction(std::uint32_t a)override{const auto task=pal4::CombatEndActionFactory::Create(a,*this);if(task){try{auto& p=ParentAt(task);p.source=d.common.actors.Retain(Id(a));p.target=d.common.actors.Retain(Id(a));}catch(...){Cancel(task);throw;}}return task;}
    struct EndRuntime final:pal4::ICombatEndActionRuntime {Impl& p;explicit EndRuntime(Impl& x):p(x){}std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}void NotifySource(std::uint32_t a)override{p.d.common.actions.EndAction(p.Id(a),p.d.common.refresh_motion);}bool SourceStateThree(std::uint32_t a)override{return p.SourceStateThree(a);}std::uint32_t ProcessDead(std::uint32_t a,std::uint32_t b)override{return p.ProcessDead(a,b);}std::uint8_t RegisterActorEvent(std::uint32_t a)override{return static_cast<std::uint8_t>(p.d.common.register_task(a));}};
    void Cancel(std::uint32_t a){auto& p=ParentAt(a);for(const auto c:p.unlinked)DeleteTask(c,1u);p.unlinked.clear();(void)gom.Destroy(p.image.container);CleanupName(a+20u);memory.UnmapBorrowed(a);parents.erase(a);}
};
CombatMagicActions::CombatMagicActions(CombatMagicActionDependencies d):impl_(std::make_unique<Impl>(std::move(d))){impl_->d.common.queue.BindDomain(*this);}
CombatViewAction CombatMagicActions::ViewAction(std::uint32_t task) const {
    const auto& p=*impl_;
    if (!p.parents.contains(task)) return {};
    const auto kind=p.ParentAt(task).image.vtable;
    if (kind!=pal4::CastMagicSequenceTask::kVtable &&
        kind!=pal4::QuickCastMagicSequenceTask::kVtable) return {};
    return {"magic","perform",p.Id(p.memory.ReadDword(task+48u))};
}
CombatMagicActions::~CombatMagicActions(){try{Close();}catch(...){std::terminate();}}
void CombatMagicActions::Close(){auto& p=*impl_;if(p.closed)return;if(!p.parents.empty() || !p.children.empty() || !p.quick_children.empty() || !p.actions.empty())throw std::logic_error("Magic tasks remain live");p.d.common.queue.UnbindDomain(*this);p.closed=true;}
bool CombatMagicActions::SupportsNormal(std::uint32_t id)const{
    const auto& p=*impl_;if(p.closed)return false;const auto it=p.d.common.data.magic.find(std::bit_cast<std::int32_t>(id));if(it==p.d.common.data.magic.end())return false;
    const auto mode=Number(it->second,"TARGET");return mode>=1u && mode<=4u && Number(it->second,"ACTTYPE")==0u;
}
std::optional<CombatSkillQuote> CombatMagicActions::Preview(std::uint32_t id,std::uint32_t source,bool repeat)const{
    if(!mods::rules::bound(magic_rules::api))return {};
    const auto& p=*impl_;
    if(p.closed || !p.d.common.actors.Contains(source) || p.d.common.actors.Kind(source)!=CombatActorKind::player)return {};
    const auto it=p.d.common.data.magic.find(std::bit_cast<std::int32_t>(id));
    if(it==p.d.common.data.magic.end())return {};
    return magic_rules::Offer(it->second,id,p.d.common.actors.Player(source),repeat);
}
std::optional<CombatRepeatCast> CombatMagicActions::Repeat(std::uint32_t id,std::uint32_t source){
    const auto offer=Preview(id,source,true);
    if(!offer)return {};
    if(!offer->allowed)return CombatRepeatCast{};
    return CombatRepeatCast{[this,id,source,offer](auto target){return CreateQuoted(id,source,target,offer);}};
}
bool CombatMagicActions::CanPlayerUse(std::uint32_t id,std::uint32_t source)const{
    const auto& p=*impl_;if(!SupportsNormal(id) || !p.d.common.actors.Contains(source) || p.d.common.actors.Kind(source)!=CombatActorKind::player)return false;
    if(const auto offer=Preview(id,source))return offer->allowed;
    const auto& row=p.d.common.data.magic.at(std::bit_cast<std::int32_t>(id));const auto& actor=p.d.common.actors.Player(source);const auto& collections=actor.Collections();
    if(std::find(collections.forbidden.begin(),collections.forbidden.end(),std::bit_cast<std::int32_t>(id))!=collections.forbidden.end())return false;
    const auto element=Number(row,"FELEMENTS");if(element>=collections.indexed.size())return false;
    const auto& learned=collections.indexed[element];
    return std::find(learned.begin(),learned.end(),id)!=learned.end() && std::bit_cast<std::int32_t>(Number(row,"CONSUMED_MP"))<=actor.CurrentStat(9u);
}
std::uint32_t CombatMagicActions::Create(std::uint32_t magic,std::uint32_t source,std::uint32_t target){
    return CreateQuoted(magic,source,target,{});
}
std::uint32_t CombatMagicActions::CreateQuoted(std::uint32_t magic,std::uint32_t source,std::uint32_t target,
        std::optional<CombatSkillQuote> repeat){
    auto& p=*impl_;if(p.closed)throw std::invalid_argument("Magic domain is closed");
    const auto it=p.d.common.data.magic.find(std::bit_cast<std::int32_t>(magic));
    if(it==p.d.common.data.magic.end())throw std::invalid_argument("unknown Magic record");
    const auto& original=it->second;
    const auto kind=Number(original,"TARGET");
    if(p.CombatInactive()){
        if(kind>5u || !p.d.notify_unready || !p.d.common.attach_dead || !p.d.common.cancel_dead)
            throw std::invalid_argument("Quick Magic requires a supported target and live death services");
    }else if((kind<1u || kind>4u) || Number(original,"ACTTYPE")!=0u){
        throw std::invalid_argument("unsupported Magic target or action type");
    }
    auto source_lease=p.d.common.actors.Retain(source),target_lease=p.d.common.actors.Retain(target);
    const auto offer=repeat?repeat:Preview(magic,source);
    auto quoted=offer?magic_rules::Reprice(original,*offer):nullptr;
    const auto& row=quoted?*quoted:original;
    auto image=std::make_shared<CombatMagicRecordImage>(p.memory,row);
    const auto task=pal4::CombatMagicActionFactory::Create(image->Address(),p.Address(source),p.Address(target),p);
    if(!task)return 0u;
    try{
        auto& parent=p.ParentAt(task);
        parent.quote=std::move(quoted);
        parent.record=std::move(image);parent.row=&row;parent.source=std::move(source_lease);parent.target=std::move(target_lease);
        return task;
    }catch(...){p.Cancel(task);throw;}
}
void CombatMagicActions::Discard(std::uint32_t task){auto& p=*impl_;(void)p.ParentAt(task);if(p.d.common.queue.Contains(task))throw std::logic_error("Magic task already published");p.Cancel(task);}
std::string_view CombatMagicActions::Name(std::uint32_t task){auto& p=*impl_;(void)p.ParentAt(task);const auto vt=p.memory.ReadDword(task);if(vt==pal4::CastMagicSequenceTask::kVtable)return "CastMagic";if(vt==pal4::QuickCastMagicSequenceTask::kVtable)return "QuickCastMagic";if(vt==pal4::CombatEndActionTask::kVtable)return "EndAction";throw std::logic_error("unknown Magic parent");}
bool CombatMagicActions::OwnsRecord(std::uint32_t record)const noexcept{
    if(!record || impl_->closed)return false;
    for(const auto& [task,parent]:impl_->parents){(void)task;if(parent->record && parent->record->Address()==record)return true;}
    return false;
}
bool CombatMagicActions::Owns(std::uint32_t a)const noexcept{return impl_->parents.contains(a);}bool CombatMagicActions::Ready(std::uint32_t a)const{return impl_->ParentAt(a).image.container.ready!=0u;}
bool CombatMagicActions::Enabled(std::uint32_t a)const{(void)impl_->ParentAt(a);return impl_->memory.ReadByte(a+40u)!=0u;}void CombatMagicActions::SetEnabled(std::uint32_t a,bool v){(void)impl_->ParentAt(a);impl_->memory.WriteByte(a+40u,v?1u:0u);}
std::uint32_t CombatMagicActions::Identity(std::uint32_t a)const{(void)impl_->ParentAt(a);return impl_->Id(impl_->memory.ReadDword(a+44u));}bool CombatMagicActions::Processed(std::uint32_t a)const{(void)impl_->ParentAt(a);return true;}
void CombatMagicActions::Prepare(std::uint32_t a){
    auto& p=*impl_;auto& parent=p.ParentAt(a);
    if(parent.prepared || p.preparing)throw std::logic_error("Magic preparation state");
    p.preparing=a;struct Guard{Impl& p;~Guard(){p.preparing=0u;}} guard{p};
    const auto vt=p.memory.ReadDword(a);
    if(vt==pal4::CastMagicSequenceTask::kVtable)(void)pal4::CastMagicSequenceTask::Start(a,p);
    else if(vt==pal4::QuickCastMagicSequenceTask::kVtable)(void)pal4::QuickCastMagicSequenceTask::Start(a,p);
    else if(vt==pal4::CombatEndActionTask::kVtable){Impl::EndRuntime end(p);(void)pal4::CombatEndActionTask::Start(a,end);}
    else throw std::logic_error("unsupported Magic parent kind");
    parent.prepared=true;
}
void CombatMagicActions::BeginWaiting(std::uint32_t a){auto& p=*impl_;auto& parent=p.ParentAt(a);if(!parent.prepared || parent.waiting)throw std::logic_error("Magic waiting state");(void)p.gom.BeginWaiting(parent.image.container);parent.waiting=true;}
void CombatMagicActions::Update(std::uint32_t a,float delta){auto& p=*impl_;auto& parent=p.ParentAt(a);if(!parent.waiting)throw std::logic_error("Magic is not waiting");(void)p.gom.Update(parent.image.container,delta);}
void CombatMagicActions::Stop(std::uint32_t a){(void)impl_->ParentAt(a);}
std::uint32_t CombatMagicActions::ResultEvent(std::uint32_t a){
    auto& p=*impl_;auto& parent=p.ParentAt(a);
    if(!parent.waiting || !parent.image.container.ready || parent.result)throw std::logic_error("Magic result unavailable");
    const auto kind=p.memory.ReadDword(a);
    std::uint32_t next{};
    if(kind==pal4::CastMagicSequenceTask::kVtable)next=pal4::CastMagicSequenceTask::Complete(a,p);
    else if(kind==pal4::QuickCastMagicSequenceTask::kVtable){
        Impl::QuickCompletion completion(p,*this);
        next=completion.Transfer(pal4::QuickCastMagicSequenceTask::Complete(a,completion));
    }else next=p.memory.ReadDword(a+36u);
    parent.result=true;
    return next;
}
void CombatMagicActions::Cancel(std::uint32_t a){impl_->Cancel(a);}
}
