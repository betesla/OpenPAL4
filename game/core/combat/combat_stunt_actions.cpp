#include "core/combat/combat_stunt_actions.h"
#include "core/combat/stunt_rules.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_stunt_action_child.h"
#include "core/combat/combat_stunt_record_image.h"
#include "core/combat/combat_quick_stunt_child.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_stunt_actor_events.h"
#include "core/combat/combat_normal_attack_effects.h"
#include "core/combat/combat_property_chain.h"
#include "core/combat/combat_skill_execution.h"
#include "core/inventory/inventory.h"
#include "core/combat/combat_task_queue.h"
#include "core/objects/object_memory.h"
#include "core/combat/original_combat_data.h"
#include "core/compat/rw_math_compat.h"
#include "core/characters/actor_direction_tasks.h"
#include "core/combat/check_protect_children.h"
#include "core/combat/check_protect_task.h"
#include "core/math/game_vector_math.h"
#include "core/characters/actor_manager_scale_metrics.h"
#include "core/characters/actor_manager_combat_animation_lookup.h"
#include "core/combat/combat_action_task_names.h"
#include "core/combat/combat_global_strings.h"
#include "core/combat/combat_end_action_task.h"
#include "core/combat/combat_stunt_sequence_task.h"
#include "core/tasks/gom_task_base.h"
#include "core/tasks/gom_task_container.h"
#include "core/combat/native_combat_fixed_position.h"
#include "core/tasks/run_task.h"
#include "core/combat/start_attack_task.h"
#include "core/combat/stunt_action_task.h"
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
std::uint32_t Number(const OriginalCombatRecord& record,std::string_view name){const auto* v=record.Find(name);if(!v || !std::holds_alternative<std::uint32_t>(*v))throw std::invalid_argument("Stunt numeric field "+std::string(name));return std::get<std::uint32_t>(*v);}
std::string Text(const OriginalCombatRecord& record,std::string_view name){const auto* v=record.Find(name);if(!v || !std::holds_alternative<std::string>(*v))throw std::invalid_argument("Stunt text field "+std::string(name));return std::get<std::string>(*v);}
bool CanPlayerUseStunt(const OriginalCombatRecord& row,std::uint32_t id,const CombatPlayerModel& model,const Inventory& inventory){
    if(Number(row,"TARGET")>5u)return false;
    const bool learned=model.HasLearnedStunt(id);
    if(!learned && !mods::rules::bound(stunt_rules::api))return false;
    const auto& blocked=model.Collections().forbidden;
    const auto gate=stunt_rules::Gate(row,id,learned,
        std::find(blocked.begin(),blocked.end(),std::bit_cast<std::int32_t>(id))!=blocked.end());
    if(!gate.allowed)return false;
    const auto costs=CombatStuntEffectRecord::FromOriginal(row);const auto depended=Number(row,"SKILL_DEPENDED");
    if(gate.check_skill && depended){const auto match=[depended](const CombatOwnedSkill& s){return !s.tombstone && std::bit_cast<std::uint32_t>(s.id)==depended;};const auto& skills=model.Skills();if(std::none_of(skills.Timed().begin(),skills.Timed().end(),match) && std::none_of(skills.Permanent().begin(),skills.Permanent().end(),match))return false;}
    const auto required=Number(row,"NEED_PROP_ID");if(gate.check_property && required && inventory.HasDefinition(required) && !inventory.Count(required))return false;
    if(model.CurrentStat(8u)<std::bit_cast<std::int32_t>(costs.rage_cost) || inventory.Money()<std::bit_cast<std::int32_t>(costs.money_cost))return false;
    for(std::size_t i=0;i<costs.item_ids.size();++i)if(costs.item_ids[i] && inventory.Count(costs.item_ids[i])<costs.item_counts[i])return false;
    return true;
}
}
struct CombatStuntActions::Impl final:pal4::IQuickStuntTransitionRuntime,pal4::IStuntSequenceRuntime,
    pal4::IQuickStuntStartRuntime,pal4::IStuntActionEmbeddedCreationRuntime,
    pal4::IFaceTaskCreationRuntime,pal4::ICheckProtectChildRuntime,pal4::IStuntActionCreationRuntime,pal4::IActorManagerScaleMetricsRuntime,pal4::IActorManagerCombatAnimationLookupRuntime,
    pal4::IGomTaskBaseRuntime,pal4::IGomTaskContainerRuntime {
    struct Image {std::uint32_t vtable{};pal4::GomTaskContainerState container{};std::array<std::byte,36> tail{};};
    static_assert(sizeof(Image)==56u);
    struct Child {pal4::GomTaskBaseState base;std::array<std::byte,196> prefix{};pal4::GomTaskBaseState embedded;std::array<std::byte,20> tail{};};
    static_assert(sizeof(Child)==336u && offsetof(Child,embedded)==256u);
    struct QuickChild {pal4::GomTaskBaseState base;std::array<std::uint32_t,4> arguments{};};
    static_assert(sizeof(QuickChild)==pal4::StuntActionEmbeddedTask::kSize);
    struct Parent {Image image;CombatActorRegistry::Lease source,target;std::shared_ptr<CombatStuntRecordImage> record;
        std::unique_ptr<OriginalCombatRecord> quote;
        const OriginalCombatRecord* row{};std::array<float,3> origin{};std::vector<std::uint32_t> unlinked;bool prepared{},waiting{},result{};};
    CombatStuntActions& owner;CombatStuntActionDependencies d;ObjectMemory& memory;
    std::map<std::uint32_t,std::unique_ptr<Parent>> parents;std::map<std::uint32_t,std::unique_ptr<Child>> children;
    std::map<std::uint32_t,std::unique_ptr<CombatStuntActionChild>> actions;
    std::map<std::uint32_t,std::unique_ptr<QuickChild>> quick_children;
    const std::vector<std::uint32_t>* completion_group{};
    std::size_t completion_cursor{};
    pal4::GomTaskBase base{*this};pal4::GomTaskContainer gom{*this,base};std::uint32_t preparing{},resolving{},unlinked_dead{};bool closed{};std::string text_buffer;
    static constexpr std::uint32_t actor_base=0x80000000u,stride=0x1000u;
    Impl(CombatStuntActions& o,CombatStuntActionDependencies value):owner(o),d(std::move(value)),memory(d.system.Memory()){
        if(!d.refresh_motion || !d.create_dead || !d.attach_dead || !d.cancel_dead || !d.register_task)throw std::invalid_argument("Stunt needs live actor and death services");
    }
    std::uint32_t Address(std::uint32_t id)const{if(!id || id>0x7ffffu || !d.actors.Contains(id))throw std::invalid_argument("Stunt actor");return actor_base+id*stride;}
    std::uint32_t Id(std::uint32_t a)const{if(a<=actor_base || (a-actor_base)%stride)throw std::invalid_argument("Stunt actor address");const auto id=(a-actor_base)/stride;(void)d.actors.Kind(id);return id;}
    Parent& ParentAt(std::uint32_t a)const{const auto it=parents.find(a);if(it==parents.end())throw std::out_of_range("foreign Stunt parent");return *it->second;}
    Child& ChildAt(std::uint32_t a)const{const auto it=children.find(a);if(it==children.end())throw std::out_of_range("foreign Stunt child");return *it->second;}
    bool HasModel(std::uint32_t id){return d.actors.Kind(id)==CombatActorKind::player?d.actors.Player(id).HasModelChild():d.actors.Monster(id).HasModelChild();}
    ICombatSceneModel& Model(std::uint32_t id){return d.actors.Kind(id)==CombatActorKind::player?d.actors.Player(id).Cache().CurrentSceneModel():d.actors.Monster(id).ModelBinding().SceneModel();}
    bool CombatInactive()override{return d.system.ReadByte(d.system.Token()+516u)!=0u;}
    std::uint32_t Allocate(std::uint32_t n)override{
        if(n==56u || n==48u){auto p=std::make_unique<Parent>();const auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&p->image,1)));try{parents.emplace(a,std::move(p));}catch(...){memory.UnmapBorrowed(a);throw;}return a;}
        if(preparing && n==pal4::StuntActionEmbeddedTask::kSize){
            auto child=std::make_unique<QuickChild>();
            const auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(child.get(),1)));
            try{quick_children.emplace(a,std::move(child));ParentAt(preparing).unlinked.push_back(a);}
            catch(...){quick_children.erase(a);memory.UnmapBorrowed(a);throw;}
            return a;
        }
        if(!preparing || (n!=pal4::FaceTask::kSize && n!=pal4::RunTask::kSize && n!=pal4::CheckProtectPositionTask::kSize && n!=pal4::StuntActionTask::kSize))throw std::invalid_argument("unsupported Stunt child allocation");
        auto p=std::make_unique<Child>();const auto a=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(p.get(),1)));try{children.emplace(a,std::move(p));ParentAt(preparing).unlinked.push_back(a);}catch(...){children.erase(a);memory.UnmapBorrowed(a);throw;}return a;
    }
    void Free(std::uint32_t a)override{if(preparing){auto& u=ParentAt(preparing).unlinked;std::erase(u,a);}memory.UnmapBorrowed(a);if(children.erase(a)+quick_children.erase(a)+parents.erase(a)!=1u)throw std::invalid_argument("foreign Stunt allocation");}
    void InitializeContainer(std::uint32_t a)override{(void)gom.Initialize(ParentAt(a-4u).image.container,0u);}
    void DestroyContainer(std::uint32_t a)override{(void)gom.Destroy(ParentAt(a-4u).image.container);}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==0x8f97d4u)return 0u; // Original Quick Stunt default empty label.
        for(const auto& n:pal4::CombatActionTaskNames::kBindings)if(a==n.buffer+4u)return a;
        if(a>actor_base && (a-actor_base)%stride==804u)return d.actors.Kind(Id(a-804u))==CombatActorKind::player?1u:2u;
        if(a>actor_base && (a-actor_base)%stride==808u)return HasModel(Id(a-808u))?a-808u+0x800u:0u;
        return memory.ReadDword(a);
    }
    std::uint8_t ReadByte(std::uint32_t a)override{return memory.ReadByte(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{memory.WriteByte(a,v);}
    float ReadFloat(std::uint32_t a)override{
        if(a>actor_base && (a-actor_base)%stride==0x800u+620u){const auto id=Id(a-(0x800u+620u));const auto sphere=ActorBindSphere(Model(id).View().actor);if(!sphere)throw std::logic_error("Stunt actor bind sphere unavailable");return (*sphere)[3];}
        return std::bit_cast<float>(memory.ReadDword(a));
    }
    void SetNameErrorFlag(std::uint32_t,std::uint8_t flag)override{if(flag>1u)throw std::invalid_argument("Stunt name mode");}
    bool AllocateName(std::uint32_t h,std::uint32_t n,std::uint8_t)override{const auto t=memory.Allocate(n+1u);memory.WriteDword(h+4u,t);memory.WriteDword(h+8u,n);memory.WriteDword(h+12u,n);return true;}
    void CopyName(std::uint32_t h,std::string_view name)override{const auto t=memory.ReadDword(h+4u);for(std::size_t i=0;i<name.size();++i)memory.WriteByte(t+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(name[i]));memory.WriteByte(t+static_cast<std::uint32_t>(name.size()),0u);}
    void CleanupName(std::uint32_t h)override{const auto t=memory.ReadDword(h+4u);if(t)(void)memory.Free(t);memory.WriteDword(h+4u,0u);}
    void SetTextErrorFlag(std::uint32_t h,std::uint8_t flag)override{if(flag>1u)throw std::invalid_argument("Stunt text flag");if(flag)CleanupName(h);}
    bool AllocateText(std::uint32_t h,std::uint32_t n,std::uint8_t f)override{return AllocateName(h,n,f);}
    void CopyText(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Stunt uses host text assignment");}
    void DetachText(std::uint32_t)override{throw std::logic_error("Stunt uses host text assignment");}
    void MoveTextBytes(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Stunt uses host text assignment");}
    void SetTextSize(std::uint32_t h,std::uint32_t n)override{memory.WriteDword(h+8u,n);}
    std::uint8_t EraseText(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Stunt uses host text assignment");}
    bool TryAssignHostText(std::uint32_t h,std::uint32_t source)override{
        const auto text=ReadText(source);(void)AllocateName(h,static_cast<std::uint32_t>(text.size()),1u);CopyName(h,text);return true;
    }
    std::uint32_t AllocateMemory(std::uint32_t n)override{return memory.Allocate(n);}
    std::uint32_t FreeMemory(std::uint32_t a)override{return memory.Free(a);}
    void CopyCString(std::uint32_t a,const char* s,std::uint32_t n)override{for(std::uint32_t i=0;i<n;++i)memory.WriteByte(a+i,static_cast<std::uint8_t>(s[i]));}
    pal4::GomTaskBaseState& TaskAt(std::uint32_t a)override{if(const auto it=quick_children.find(a);it!=quick_children.end())return it->second->base;if(const auto it=children.find(a);it!=children.end())return it->second->base;if(a>=256u){const auto it=children.find(a-256u);if(it!=children.end())return it->second->embedded;}throw std::out_of_range("foreign Stunt GOM child");}
    void ConstructBase(std::uint32_t a)override{(void)base.Construct(TaskAt(a));}
    void ConstructNameNode(std::uint32_t a)override{memory.WriteDword(a,0xffffffffu);memory.WriteDword(a+4u,0u);}
    void DestroyEffectSlot(std::uint32_t a)override{if(memory.ReadDword(a+4u) || memory.ReadDword(a+12u))throw std::logic_error("live Stunt effect slot");}
    void DestroyGenericBase(std::uint32_t a)override{(void)base.Destroy(TaskAt(a));}
    void DestroyCombatBase(std::uint32_t a)override{DestroyGenericBase(a);}
    void DestroyMessageBase(std::uint32_t a)override{for(unsigned i=5;i>0;--i)DestroyEffectSlot(a+96u+24u*(i-1u));CleanupName(a+64u);DestroyCombatBase(a);}
    void DestroyEmbeddedBase(std::uint32_t a)override{(void)base.Destroy(TaskAt(a));}
    void DeleteTask(std::uint32_t a,std::uint32_t flags)override{
        if(flags!=1u)throw std::invalid_argument("Stunt child deletion flags");
        if(TaskAt(a).vtable==pal4::StuntActionTask::kVtable){if(const auto it=actions.find(a);it!=actions.end()){it->second->Stop();actions.erase(it);}DestroyEmbeddedBase(a+256u);DestroyMessageBase(a);}
        else DestroyGenericBase(a);
        Free(a);
    }
    bool IsWaitComplete(std::uint32_t a)override{return base.IsWaitComplete(TaskAt(a));}
    const std::vector<std::uint32_t>& SameStage(std::uint32_t actor) const {
        return d.actors.Kind(actor)==CombatActorKind::player?d.stage->PlayerStage():d.stage->Stage();
    }
    void RunQuick(std::uint32_t child){
        const auto& parent=ParentAt(memory.ReadDword(child+56u)-4u);
        const auto record=memory.ReadDword(child+68u);
        if(!parent.row || !parent.record || parent.record->Address()!=record)
            throw std::logic_error("Quick Stunt child lost its original record");
        CombatStuntEffectServices services;
        services.notify_stunt=[this,record](auto actor,auto,auto target){d.stunt_events.Stunt(actor,target,record);};
        services.change_stat=[this](auto actor,auto field,auto delta){
            if(d.actors.Kind(actor)==CombatActorKind::player)
                (void)d.actors.Player(actor).AddCurrentStat(field,delta);
            else{
                auto& monster=d.actors.Monster(actor);
                const auto old=std::bit_cast<std::uint32_t>(monster.CurrentStat(field));
                (void)monster.SetCurrentStat(field,std::bit_cast<std::int32_t>(old+std::bit_cast<std::uint32_t>(delta)));
            }
        };
        services.change_money=[this](auto actor,auto delta){
            if(d.actors.Kind(actor)==CombatActorKind::player)(void)d.inventory->AdjustMoney(delta);
        };
        services.change_item=[this](auto actor,auto item,auto delta)->std::uint32_t{
            if(d.actors.Kind(actor)!=CombatActorKind::player)return 0u;
            d.inventory->Add(item,delta);
            return d.inventory->Count(item);
        };
        services.group_scale=[this]{return d.formulas->FloatAt(26u);};
        services.same_stage=[this](auto actor){return SameStage(actor);};
        services.eligible=[this](auto actor){return d.state_queries.SecondaryState(actor)!=3u;};
        services.allows_action=[this](auto actor,auto mode){return d.skills.Property(actor).AllowsDamage(static_cast<std::int32_t>(mode));};
        services.ready=[this](auto actor){return d.state.ReadyForAction(actor);};
        services.notify_hit=[this](auto target,auto actor,auto){d.stunt_events.Received(target,actor);};
        services.trigger_skill=[this](auto actor,auto skill,auto target){
            d.skills.TriggerSkillForTarget(actor,skill,target);
            if(d.observe_impact)d.observe_impact(actor,skill,target);
        };
        services.set_state12=[this](auto target,auto actor){d.skills.ProcessActorSkillBatch(target,12u,actor);return 0u;};
        services.set_state_one=[this](auto target){d.refresh_motion(target,1u);return 0u;};
        CombatQuickStuntChild impact(d.actors,std::move(services),child,record,
            CombatStuntEffectRecord::FromOriginal(*parent.row),Id(memory.ReadDword(child+60u)),Id(memory.ReadDword(child+64u)));
        (void)impact.Start();
        impact.Close();
    }
    void BeginRun(std::uint32_t a)override{
        if(TaskAt(a).vtable==pal4::StuntActionEmbeddedTask::kVtable){RunQuick(a);return;}
        if(TaskAt(a).vtable==pal4::FaceTask::kVtable){(void)pal4::FaceTask::Process(a,*this);return;}
        if(TaskAt(a).vtable==pal4::CheckProtectPositionTask::kVtable){(void)pal4::TranslateActorTask::Process(a,*this);return;}
        if(TaskAt(a).vtable==pal4::RunTask::kVtable){RunRuntime run(*this);(void)pal4::RunTask::Process(a,run);return;}
        if(TaskAt(a).vtable!=pal4::StuntActionTask::kVtable)throw std::logic_error("unsupported Stunt GOM child");
        const auto parent=memory.ReadDword(a+56u);auto& p=ParentAt(parent-4u);if(!p.row || !p.record)throw std::logic_error("Stunt child lost its record");
        const auto animation=std::string(ReadText(a+64u));
        auto runtime=std::make_unique<CombatStuntActionChild>(memory,d.actors,d.skill_system,d.skills,d.actions,d.stunt_events,d.player_events,d.monster_events,d.state,d.reactions,d.attachments,d.motion,d.effects,d.messages,d.effect_messages,d.router,d.frame_scale,a,p.record->Address(),CombatStuntEffectRecord::FromOriginal(*p.row),Id(memory.ReadDword(a+316u)),Id(memory.ReadDword(a+320u)),animation,Text(*p.row,"TARGET_EF"),Text(*p.row,"TARGET_BIND"),d.reset_player_model,d.observe_impact,CombatStuntGroupTargets{d.stage,d.formulas,&d.state_queries,d.inventory});
        auto [it,inserted]=actions.emplace(a,std::move(runtime));if(!inserted)throw std::logic_error("Stunt child already active");
        try{it->second->Start();}catch(...){actions.erase(it);throw;}
    }
    void Tick(std::uint32_t a,float delta)override{if(TaskAt(a).vtable==pal4::RunTask::kVtable){RunRuntime run(*this);(void)pal4::RunTask::UpdatePosition(a,delta,run);}else if(TaskAt(a).vtable==pal4::StuntActionTask::kVtable){auto& action=*actions.at(a);action.Tick();action.SyncAttachments();}}
    bool IsDurationComplete(std::uint32_t a)override{if(TaskAt(a).vtable==pal4::StuntActionTask::kVtable)return actions.at(a)->Complete();return pal4::GomTaskBase::IsDurationComplete(TaskAt(a));}
    void Finish(std::uint32_t a)override{if(TaskAt(a).vtable==pal4::StuntActionTask::kVtable){actions.at(a)->Stop();actions.erase(a);}}
    std::array<float,3> ActorChildPosition(std::uint32_t a)override{return Model(Id(a)).View().position;}
    void NormalizeVector(std::array<float,3>& v)override{(void)rw_math::Normalize(v,v);}
    float ActorClampedChildSize(std::uint32_t a)override{return static_cast<float>(pal4::ActorManagerScaleMetrics::ClampedSize(a,*this));}
    std::array<float,3> ActorTargetPosition(std::uint32_t a)override{return pal4::NativeCombatFixedPosition(d.actors.Kind(Id(a))==CombatActorKind::player);}
    void NotifySource(std::uint32_t a)override{d.actions.StartAction(Id(a));}
    std::uint32_t StuntMovementMode(std::uint32_t r)override{return memory.ReadDword(r+136u);}
    struct RunRuntime final:pal4::IRunTaskCreationRuntime {
        Impl& p;explicit RunRuntime(Impl& value):p(value){}
        std::uint32_t Allocate(std::uint32_t n)override{return p.Allocate(n);}
        void Free(std::uint32_t a)override{p.Free(a);}
        void ConstructBase(std::uint32_t a)override{p.ConstructBase(a);}
        std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}
        void WriteWord(std::uint32_t a,std::uint32_t v)override{p.WriteWord(a,v);}
        float ReadFloat(std::uint32_t a)override{return p.ReadFloat(a);}
        void WriteFloat(std::uint32_t a,float v)override{p.memory.WriteDword(a,std::bit_cast<std::uint32_t>(v));}
        pal4::RunTaskPosition ChildPosition(std::uint32_t a)override{const auto v=p.ActorChildPosition(a);return {v[0],v[1],v[2]};}
        double CalculateMagnitude(const pal4::RunTaskPosition& v)override{return pal4::GameVectorMath::ApproximateMagnitude({v.x,v.y,v.z});}
        void Normalize(pal4::RunTaskPosition& v)override{std::array<float,3> x{v.x,v.y,v.z};p.NormalizeVector(x);v={x[0],x[1],x[2]};}
        void NotifyRun(std::uint32_t a,std::uint32_t payload,std::uint32_t mode)override{
            if(payload!=pal4::RunTask::kRunPayload || mode!=1u)throw std::invalid_argument("Stunt run animation route");
            const auto id=p.Id(a);const auto touch=[&]{(void)p.d.skills.SkillSystemAddress();};
            if(p.d.actors.Kind(id)==CombatActorKind::player)p.d.actors.Player(id).Cache().PlayAction("z02",1,touch);
            else p.d.actors.Monster(id).ModelBinding().PlayAction("z02",1,touch);
        }
        int SetChildPosition(std::uint32_t a,const pal4::RunTaskPosition& v,std::uint32_t mode)override{
            if(mode)throw std::invalid_argument("Stunt run position mode");p.Model(p.Id(a)).SetPosition({v.x,v.y,v.z});return 1;
        }
    };
    std::uint32_t CreateChildTask(std::uint32_t factory)override{
        if(factory==pal4::StartAttackApproachFactory::kPrimaryVtable)return pal4::FaceTask::Create(*this);
        if(factory==pal4::StartAttackApproachFactory::kSecondaryVtable){RunRuntime run(*this);return pal4::RunTask::Create(run);}
        if(factory==pal4::CheckProtectSubtaskFactory::kPositionVtable)return pal4::CheckProtectPositionTask::Create(*this);
        if(factory==pal4::StuntChildFactory::kVtable)return pal4::StuntActionTask::Create(*this);
        if(factory==pal4::QuickStuntChildFactory::kVtable)return pal4::StuntActionEmbeddedTask::Create(*this);
        throw std::logic_error("unsupported Stunt child factory");
    }
    void AddTaskAndInitialize(std::uint32_t c,std::uint32_t a,std::uint32_t text,const std::array<std::uint32_t,3>& timing)override{
        if(!preparing || c!=preparing+4u)throw std::invalid_argument("Stunt child container");
        auto& p=ParentAt(preparing);const auto it=std::find(p.unlinked.begin(),p.unlinked.end(),a);if(it==p.unlinked.end())throw std::invalid_argument("foreign unlinked Stunt child");
        std::string name;for(const auto& n:pal4::CombatActionTaskNames::kBindings)if(text==n.buffer+4u)name=std::string(n.text);
        if(name.empty() && text!=0x841964u)throw std::invalid_argument("Stunt child name");
        (void)gom.AddTaskAndInitialize(p.image.container,c,TaskAt(a),a,name.c_str(),{timing[0],std::bit_cast<float>(timing[1]),std::bit_cast<float>(timing[2])});p.unlinked.erase(it);
    }
    struct SetTargetRuntime final:pal4::IRunTaskRuntime {
        Impl& p;explicit SetTargetRuntime(Impl& value):p(value){}
        void ConstructBase(std::uint32_t)override{throw std::logic_error("unexpected run creation");}
        std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}void WriteWord(std::uint32_t a,std::uint32_t v)override{p.WriteWord(a,v);}
        float ReadFloat(std::uint32_t)override{throw std::logic_error("unexpected run float");}void WriteFloat(std::uint32_t,float)override{throw std::logic_error("unexpected run float");}
        pal4::RunTaskPosition ChildPosition(std::uint32_t)override{throw std::logic_error("unexpected run position");}
        double CalculateMagnitude(const pal4::RunTaskPosition&)override{throw std::logic_error("unexpected run magnitude");}
        void Normalize(pal4::RunTaskPosition&)override{throw std::logic_error("unexpected run normalization");}
        void NotifyRun(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected run action");}
        int SetChildPosition(std::uint32_t,const pal4::RunTaskPosition&,std::uint32_t)override{throw std::logic_error("unexpected run position");}
    };
    void SetApproachTaskTarget(std::uint32_t a,std::uint32_t actor,const std::array<float,3>& pos)override{
        const auto temp=memory.Allocate(12u);struct Guard{ObjectMemory& m;std::uint32_t a;~Guard(){(void)m.Free(a);}} guard{memory,temp};
        for(unsigned i=0;i<3;++i)memory.WriteDword(temp+4u*i,std::bit_cast<std::uint32_t>(pos[i]));
        SetTargetRuntime runtime(*this);(void)pal4::RunTask::SetTarget(a,actor,temp,runtime);
    }
    std::uint32_t ActorStuntText(std::uint32_t actor,std::uint32_t r)override{return d.actors.Kind(Id(actor))==CombatActorKind::player?r+144u:pal4::ActorManagerCombatAnimationLookup::FromSecondaryName(actor,r,*this);}
    std::string_view ReadText(std::uint32_t header)override{
        if(header==pal4::ActorManagerCombatAnimationLookup::kMissingAnimation)return pal4::CombatGlobalStrings::kPhysicalAttackAnimation;
        const auto address=memory.ReadDword(header+4u),length=memory.ReadDword(header+8u);text_buffer.clear();text_buffer.reserve(length);for(std::uint32_t i=0;i<length;++i)text_buffer.push_back(static_cast<char>(memory.ReadByte(address+i)));return text_buffer;
    }
    bool FindAnimation(std::uint32_t child,std::string_view name)override{
        if(!child)return false;
        if(child<0x800u)throw std::invalid_argument("Stunt animation child");
        const auto id=Id(child-0x800u);const auto& clips=Model(id).View().actor.clips;
        return std::any_of(clips.begin(),clips.end(),[&](const auto& clip){const auto full=clip.name+".anm";return full.size()==name.size() && std::equal(full.begin(),full.end(),name.begin(),[](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);});});
    }
    pal4::ActorDirectionVector ChildPosition(std::uint32_t a)override{const auto v=ActorChildPosition(a);return {v[0],v[1],v[2]};}
    void Normalize(pal4::ActorDirectionVector& v)override{std::array<float,3> x{v.x,v.y,v.z};NormalizeVector(x);v={x[0],x[1],x[2]};}
    double AngleRadians(float v)override{return std::acos(static_cast<double>(v));}
    void SetPosition(std::uint32_t a,std::uint32_t pos,std::uint32_t mode)override{if(mode)throw std::invalid_argument("Stunt Face position mode");Model(Id(a)).SetPosition({ReadFloat(pos),ReadFloat(pos+4u),ReadFloat(pos+8u)});}
    void SetFacing(std::uint32_t a,const pal4::ActorDirectionVector& v,std::uint32_t mode)override{if(mode)throw std::invalid_argument("Stunt Face rotation mode");Model(Id(a)).SetRotationDegrees({v.x,v.y,v.z});}
    void SetPrepareState(std::uint32_t,std::uint32_t)override{throw std::logic_error("Stunt Face cannot set preparation state");}
    bool CombatActive()override{
        const auto state=d.system.ReadWord(d.system.Token()+508u);
        return state>=2u && state<=5u;
    }
    bool IsActorReady(std::uint32_t actor)override{return d.state.ReadyForAction(Id(actor));}
    std::uint32_t OpenIterator(std::uint32_t target,std::uint32_t slot)override{
        if(slot!=464u || completion_group)throw std::logic_error("Quick Stunt target stage iterator");
        completion_group=&SameStage(Id(target));completion_cursor=0u;return 1u;
    }
    bool IteratorAtEnd(std::uint32_t token)override{
        if(token!=1u || !completion_group)throw std::invalid_argument("foreign Quick Stunt iterator");
        return completion_cursor>=completion_group->size();
    }
    std::uint32_t IteratorCurrent(std::uint32_t token)override{
        if(IteratorAtEnd(token))throw std::out_of_range("Quick Stunt iterator exhausted");
        return Address(completion_group->at(completion_cursor));
    }
    void IteratorNext(std::uint32_t token)override{
        // Death handling can remove the current position from the live stage.
        if(!IteratorAtEnd(token))++completion_cursor;
    }
    void DestroyIterator(std::uint32_t token,std::uint32_t flags)override{
        if(token!=1u || flags!=1u || !completion_group)throw std::invalid_argument("foreign Quick Stunt iterator");
        completion_group=nullptr;
    }
    void NotifyUnreadyActor(std::uint32_t actor,std::uint32_t source)override{d.notify_unready(Id(actor),Id(source));}
    bool SourceStateThree(std::uint32_t a)override{return d.state_queries.SecondaryState(Id(a))==3u;}
    std::uint32_t CreateDeadAction(std::uint32_t a,std::uint32_t b)override{if(unlinked_dead)throw std::logic_error("Stunt dead action already pending");return unlinked_dead=d.create_dead(Id(a),Id(b));}
    void AttachDeadSuccessor(std::uint32_t dead,std::uint32_t next)override{if(!dead || dead!=unlinked_dead || !next || !resolving)throw std::logic_error("Stunt death successor");try{auto& from=ParentAt(resolving);auto& end=ParentAt(next);end.source=d.actors.Retain(Id(memory.ReadDword(next+44u)));end.target=d.actors.Retain(Id(memory.ReadDword(next+44u)));end.record=from.record;end.row=from.row;d.attach_dead(dead,next,owner);unlinked_dead=0u;}catch(...){Cancel(next);throw;}}
    struct EndActionRuntime final:pal4::ICombatEndActionRuntime {
        Impl& p;explicit EndActionRuntime(Impl& v):p(v){}
        std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}
        void NotifySource(std::uint32_t a)override{p.d.actions.EndAction(p.Id(a),p.d.refresh_motion);}
        bool SourceStateThree(std::uint32_t a)override{return p.SourceStateThree(a);}
        std::uint32_t ProcessDead(std::uint32_t a,std::uint32_t b)override{return p.d.create_dead(p.Id(a),p.Id(b));}
        std::uint8_t RegisterActorEvent(std::uint32_t a)override{return static_cast<std::uint8_t>(p.d.register_task(a));}
    };
    struct EndRuntime final:pal4::IEndStuntStartRuntime {
        Impl& p;explicit EndRuntime(Impl& v):p(v){}
        std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}void WriteWord(std::uint32_t a,std::uint32_t v)override{p.WriteWord(a,v);}
        std::uint32_t CreateChildTask(std::uint32_t f)override{return p.CreateChildTask(f);}
        void AddTaskAndInitialize(std::uint32_t c,std::uint32_t a,std::uint32_t n,const std::array<std::uint32_t,3>& t)override{p.AddTaskAndInitialize(c,a,n,t);}
        pal4::StuntActorPosition ActorPosition(std::uint32_t actor)override{
            if(!p.preparing || p.Id(actor)!=p.Id(p.memory.ReadDword(p.preparing+44u)))throw std::invalid_argument("Stunt return source");
            return {1u,p.ParentAt(p.preparing).origin};
        }
        std::uint32_t SetApproachTaskTarget(std::uint32_t child,std::uint32_t actor,const pal4::StuntActorPosition& position)override{
            p.SetApproachTaskTarget(child,actor,position.values);return 1u;
        }
    };
    void Cancel(std::uint32_t a){auto& p=ParentAt(a);while(!p.unlinked.empty()){const auto child=p.unlinked.back();p.unlinked.pop_back();DeleteTask(child,1u);}(void)gom.Destroy(p.image.container);CleanupName(a+20u);memory.UnmapBorrowed(a);parents.erase(a);}
};
CombatStuntActions::CombatStuntActions(CombatStuntActionDependencies d):impl_(std::make_unique<Impl>(*this,std::move(d))){impl_->d.queue.BindDomain(*this);}
CombatViewAction CombatStuntActions::ViewAction(std::uint32_t task) const {
    const auto& p=*impl_;
    if (!p.parents.contains(task)) return {};
    const auto kind=p.ParentAt(task).image.vtable;
    const bool returning=kind==pal4::EndStuntSequenceTask::kVtable;
    if (!returning && kind!=pal4::StuntSequenceTask::kVtable &&
        kind!=pal4::QuickStuntSequenceTask::kVtable) return {};
    return {"stunt",returning ? "return" : "perform",p.Id(p.memory.ReadDword(task+48u))};
}
CombatStuntActions::~CombatStuntActions(){try{Close();}catch(...){std::terminate();}}
void CombatStuntActions::Close(){auto& p=*impl_;if(p.closed)return;if(!p.parents.empty() || !p.children.empty() || !p.quick_children.empty() || !p.actions.empty())throw std::logic_error("Stunt tasks remain live");p.d.queue.UnbindDomain(*this);p.closed=true;}
std::uint32_t CombatStuntActions::CreateSkill(CombatAiSkillKind kind,std::uint32_t skill,std::uint32_t source,std::uint32_t target){
    auto& p=*impl_;
    if(p.closed || kind!=CombatAiSkillKind::stunt)throw std::invalid_argument("unsupported Stunt action mode");
    const bool quick=p.CombatInactive();
    const bool player=p.d.actors.Kind(source)==CombatActorKind::player;
    if(player && (!p.d.stage || !p.d.formulas || !p.d.inventory))throw std::logic_error("player Stunt requires live stage, formulas and inventory");
    if(quick && (!p.d.stage || !p.d.formulas || !p.d.notify_unready ||
                 (p.d.actors.Kind(source)==CombatActorKind::player && !p.d.inventory)))
        throw std::invalid_argument("Quick Stunt requires live stage, formula, death and player inventory services");
    const auto it=p.d.data.stunt.find(std::bit_cast<std::int32_t>(skill));if(it==p.d.data.stunt.end())throw std::invalid_argument("unknown Stunt record");
    const auto target_kind=Number(it->second,"TARGET");
    if(target_kind>5u)throw std::invalid_argument("unsupported Stunt target kind");
    if((target_kind==3u || target_kind==4u) && (!p.d.stage || !p.d.formulas))throw std::logic_error("group Stunt requires live stage and formulas");
    auto quoted=player?stunt_rules::Quote(it->second,skill):nullptr;
    const auto& row=quoted?*quoted:it->second;
    if(player && !CanPlayerUseStunt(row,skill,p.d.actors.Player(source),*p.d.inventory))throw std::invalid_argument("unavailable player Stunt");
    auto source_lease=p.d.actors.Retain(source),target_lease=p.d.actors.Retain(target);
    auto image=std::make_shared<CombatStuntRecordImage>(p.memory,row);const auto task=pal4::CombatStuntActionFactory::Create(image->Address(),p.Address(source),p.Address(target),p);
    if(!task)return 0u;
    try {
        auto& parent=p.ParentAt(task);
        parent.record=std::move(image);
        parent.quote=std::move(quoted);
        parent.row=&row;
        // Only visible Stunts move back to their original scene position.
        // Quick Combat actors deliberately have no scene model.
        if(!quick)parent.origin=p.Model(source).View().position;
        parent.source=std::move(source_lease);
        parent.target=std::move(target_lease);
        return task;
    }
    catch(...){p.Cancel(task);throw;}
}
std::optional<CombatSkillQuote> CombatStuntActions::Preview(std::uint32_t skill,std::uint32_t source)const{
    if(!mods::rules::bound(stunt_rules::api))return {};
    const auto& p=*impl_;
    if(p.closed || !p.d.inventory || !p.d.actors.Contains(source) || p.d.actors.Kind(source)!=CombatActorKind::player)return {};
    const auto it=p.d.data.stunt.find(std::bit_cast<std::int32_t>(skill));
    if(it==p.d.data.stunt.end())return {};
    const auto quoted=stunt_rules::Quote(it->second,skill);
    const auto& row=quoted?*quoted:it->second;
    return CombatSkillQuote{std::bit_cast<std::int32_t>(Number(row,"CONSUMED_RAGE")),
        CanPlayerUseStunt(row,skill,p.d.actors.Player(source),*p.d.inventory)};
}
bool CombatStuntActions::CanPlayerUse(std::uint32_t skill,std::uint32_t source)const{auto& p=*impl_;if(p.closed || !p.d.inventory || !p.d.actors.Contains(source) || p.d.actors.Kind(source)!=CombatActorKind::player)return false;const auto it=p.d.data.stunt.find(std::bit_cast<std::int32_t>(skill));if(it==p.d.data.stunt.end())return false;
    const auto quoted=stunt_rules::Quote(it->second,skill);
    return CanPlayerUseStunt(quoted?*quoted:it->second,skill,p.d.actors.Player(source),*p.d.inventory);
}
std::uint32_t CombatStuntActions::CreateFlee(std::uint32_t){throw std::logic_error("Stunt domain does not own Flee");}
std::string_view CombatStuntActions::Name(std::uint32_t task){auto& p=*impl_;(void)p.ParentAt(task);const auto vt=p.memory.ReadDword(task);if(vt==pal4::StuntSequenceTask::kVtable)return "Stunt";if(vt==pal4::QuickStuntSequenceTask::kVtable)return "QuickStunt";if(vt==pal4::EndStuntSequenceTask::kVtable)return "EndStunt";if(vt==pal4::CombatEndActionTask::kVtable)return "EndAction";throw std::logic_error("unknown Stunt parent");}
bool CombatStuntActions::Publish(std::uint32_t task){auto& p=*impl_;auto& parent=p.ParentAt(task);if(parent.prepared || p.d.queue.Contains(task))throw std::invalid_argument("Stunt candidate already published");return p.d.queue.Register(task)!=0u;}
void CombatStuntActions::Discard(std::uint32_t task){auto& p=*impl_;auto& parent=p.ParentAt(task);if(parent.prepared || p.d.queue.Contains(task))throw std::invalid_argument("Stunt candidate already published");p.Cancel(task);}
bool CombatStuntActions::Owns(std::uint32_t task)const noexcept{return impl_->parents.contains(task);}
bool CombatStuntActions::OwnsRecord(std::uint32_t record)const noexcept{
    if(!record || impl_->closed)return false;
    for(const auto& [task,parent]:impl_->parents){(void)task;if(parent->record && parent->record->Address()==record)return true;}
    return false;
}
bool CombatStuntActions::Ready(std::uint32_t task)const{return impl_->ParentAt(task).image.container.ready!=0u;}
bool CombatStuntActions::Enabled(std::uint32_t task)const{(void)impl_->ParentAt(task);return impl_->memory.ReadByte(task+40u)!=0u;}
void CombatStuntActions::SetEnabled(std::uint32_t task,bool enabled){(void)impl_->ParentAt(task);impl_->memory.WriteByte(task+40u,enabled?1u:0u);}
std::uint32_t CombatStuntActions::Identity(std::uint32_t task)const{(void)impl_->ParentAt(task);return impl_->Id(impl_->memory.ReadDword(task+44u));}
bool CombatStuntActions::Processed(std::uint32_t task)const{(void)impl_->ParentAt(task);return true;}
void CombatStuntActions::Prepare(std::uint32_t task){
    auto& p=*impl_;auto& parent=p.ParentAt(task);if(parent.prepared || p.preparing)throw std::logic_error("Stunt parent preparation state");p.preparing=task;struct Reset{Impl& p;~Reset(){p.preparing=0;}} reset{p};
    const auto vt=p.memory.ReadDword(task);
    if(vt==pal4::StuntSequenceTask::kVtable)(void)pal4::StuntSequenceTask::Start(task,p);
    else if(vt==pal4::QuickStuntSequenceTask::kVtable)(void)pal4::QuickStuntSequenceTask::Start(task,p);
    else if(vt==pal4::EndStuntSequenceTask::kVtable){Impl::EndRuntime end(p);(void)pal4::EndStuntSequenceTask::Start(task,end);}
    else if(vt==pal4::CombatEndActionTask::kVtable){Impl::EndActionRuntime end(p);(void)pal4::CombatEndActionTask::Start(task,end);}
    else throw std::logic_error("unsupported Stunt parent kind");
    parent.prepared=true;
}
void CombatStuntActions::BeginWaiting(std::uint32_t task){auto& p=*impl_;auto& parent=p.ParentAt(task);if(!parent.prepared || parent.waiting)throw std::logic_error("Stunt waiting state");(void)p.gom.BeginWaiting(parent.image.container);parent.waiting=true;}
void CombatStuntActions::Update(std::uint32_t task,float delta){auto& p=*impl_;auto& parent=p.ParentAt(task);if(!parent.waiting)throw std::logic_error("Stunt is not waiting");(void)p.gom.Update(parent.image.container,delta);}
void CombatStuntActions::Stop(std::uint32_t task){auto& p=*impl_;(void)p.ParentAt(task);if(p.memory.ReadDword(task)==pal4::EndStuntSequenceTask::kVtable){const auto actor=p.Id(p.memory.ReadDword(task+44u));p.d.actions.EndAction(actor,p.d.refresh_motion);if(p.d.observe_completion)p.d.observe_completion(actor);}}
std::uint32_t CombatStuntActions::ResultEvent(std::uint32_t task){
    auto& p=*impl_;auto& parent=p.ParentAt(task);if(!parent.waiting || !parent.image.container.ready || parent.result || p.resolving)throw std::logic_error("Stunt result unavailable");
    p.resolving=task;struct Reset{Impl& p;~Reset(){p.resolving=0u;}} reset{p};std::uint32_t next{};
    try{
        const auto vt=p.memory.ReadDword(task);
        if(vt==pal4::StuntSequenceTask::kVtable)next=pal4::StuntSequenceTask::CreateNext(task,p);
        else if(vt==pal4::QuickStuntSequenceTask::kVtable)next=pal4::QuickStuntSequenceTask::CreateNext(task,p);
        else if(vt==pal4::EndStuntSequenceTask::kVtable)next=p.memory.ReadDword(task+36u);
        if(next && p.parents.contains(next)){
            auto& successor=p.ParentAt(next);
            successor.record=parent.record;successor.row=parent.row;successor.origin=parent.origin;
            successor.source=p.d.actors.Retain(p.Id(p.memory.ReadDword(next+44u)));
            if(p.memory.ReadDword(next)==pal4::EndStuntSequenceTask::kVtable)
                successor.target=p.d.actors.Retain(p.Id(p.memory.ReadDword(next+48u)));
        }
    }catch(...){if(next && p.parents.contains(next))p.Cancel(next);if(p.unlinked_dead){p.d.cancel_dead(p.unlinked_dead);p.unlinked_dead=0u;}throw;}
    parent.result=true;return next;
}
void CombatStuntActions::Cancel(std::uint32_t task){impl_->Cancel(task);}
}
