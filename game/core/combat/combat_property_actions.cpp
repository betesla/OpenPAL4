#include "core/combat/combat_property_actions.h"

#include "core/characters/actor_direction_tasks.h"
#include "core/combat/cast_property_action_task.h"
#include "core/combat/combat_action_task_names.h"
#include "core/combat/combat_end_action_task.h"
#include "core/combat/combat_property_action_creation.h"
#include "core/combat/combat_use_property_sequence_task.h"
#include "core/tasks/gom_task_base.h"
#include "core/tasks/gom_task_container.h"
#include "core/combat/native_combat_fixed_position.h"
#include "core/combat/throw_property_action_task.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/portable_combat_actor_state_queries.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_property_live_child.h"
#include "core/combat/combat_property_record_image.h"
#include "core/combat/combat_property_throw_projectile.h"
#include "core/combat/combat_task_queue.h"
#include "core/objects/object_memory.h"
#include "core/resources/original_database.h"
#include "core/compat/rw_math_compat.h"
#include "core/combat/start_attack_task.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace pal4::portable {
namespace {
constexpr std::uint32_t actor_base=0x80000000u,actor_stride=0x1000u;

template<std::size_t Size,std::size_t Embedded>
struct PropertyChildImage {
    pal4::GomTaskBaseState base;
    std::array<std::byte,Embedded-sizeof(base)> prefix{};
    pal4::GomTaskBaseState embedded;
    std::array<std::byte,Size-Embedded-sizeof(embedded)> tail{};
};

using DirectImage=PropertyChildImage<pal4::PropertyActionTask::kSize,240>;
using CastImage=PropertyChildImage<pal4::CastPropertyActionTask::kSize,232>;
static_assert(sizeof(DirectImage)==324 && offsetof(DirectImage,embedded)==240);
static_assert(sizeof(CastImage)==328 && offsetof(CastImage,embedded)==232);
struct ThrowImage {
    pal4::GomTaskBaseState base;
    std::array<std::byte,180> prefix{};
    pal4::GomTaskBaseState flight;
    std::array<std::byte,28> flightOperands{};
    pal4::GomTaskBaseState embedded;
    std::array<std::byte,24> tail{};
};
static_assert(sizeof(ThrowImage)==412 && offsetof(ThrowImage,flight)==240 && offsetof(ThrowImage,embedded)==328);
struct FaceImage {
    pal4::GomTaskBaseState base;
    std::array<std::uint32_t,4> tail{};
};
static_assert(sizeof(FaceImage)==pal4::FaceTask::kSize);
}

struct CombatPropertyActions::Impl final : pal4::IUsePropertySequenceStartRuntime,
    pal4::IUsePropertyTransitionRuntime,pal4::ICombatEndActionRuntime,
    pal4::ICombatPropertyActionCreationRuntime,pal4::IFaceTaskCreationRuntime,
    pal4::IGomTaskBaseRuntime,pal4::IGomTaskContainerRuntime {
    struct ParentImage {
        std::uint32_t vtable{};
        pal4::GomTaskContainerState container;
        std::array<std::uint32_t,9> tail{};
    };
    static_assert(sizeof(ParentImage)==56 && offsetof(ParentImage,container)==4);
    enum class Phase { cold, preparing, prepared, waiting };
    struct Parent {
        ParentImage image;
        CombatActorRegistry::Lease source,target;
        std::unique_ptr<CombatPropertyRecordImage> record;
        CombatPropertyRecord data;
        std::vector<std::uint32_t> unlinked;
        Phase phase{};
        bool resultTaken{};
    };
    struct Child {
        std::variant<FaceImage,DirectImage,CastImage,ThrowImage> image;
        std::unique_ptr<CombatPropertyThrowProjectile> projectile;
        std::unique_ptr<CombatPropertyLiveChild> action;
        std::uint32_t parent{};
    };

    CombatPropertyActionDependencies deps;
    CombatStuntActionDependencies& common;
    ObjectMemory& memory;
    CombatPropertyCatalog catalog;
    std::map<std::uint32_t,bool> castByItem;
    std::map<std::uint32_t,std::unique_ptr<Parent>> parents;
    std::map<std::uint32_t,std::unique_ptr<Child>> children;
    pal4::GomTaskBase base{*this};
    pal4::GomTaskContainer gom{*this,base};
    CombatPropertyActions& owner;
    std::uint32_t preparing{};
    bool closed{};

    Impl(CombatPropertyActions& outer,CombatPropertyActionDependencies dependencies)
        :deps(std::move(dependencies)),common(deps.common),memory(common.system.Memory()),catalog(deps.database),owner(outer) {
        if(!common.inventory || !common.refresh_motion || !common.create_dead ||
           !common.attach_dead || !common.cancel_dead || !common.register_task)
            throw std::invalid_argument("Property combat requires live inventory, motion and death owners");
        const auto& table=deps.database.property_table;
        const auto column=[&](std::string_view name) {
            const auto found=std::find_if(table.fields.begin(),table.fields.end(),[&](const auto& field){return field.name==name;});
            if(found==table.fields.end())throw std::invalid_argument("Missing Property definition field " + std::string(name));
            return static_cast<std::size_t>(found-table.fields.begin());
        };
        const auto id=column("ID"),cast=column("PA_ATK_TYPE");
        for(const auto& row:table.rows)
            castByItem.emplace(std::get<std::uint32_t>(row.at(id)),std::get<std::uint32_t>(row.at(cast))!=0u);
    }

    Parent& ParentAt(std::uint32_t task) const {return *parents.at(task);}
    Child& ChildAt(std::uint32_t task) const {return *children.at(task);}
    std::uint32_t Address(std::uint32_t id) const {
        if(!id || id>0x7ffffu || !common.actors.Contains(id))throw std::invalid_argument("Property actor identity");
        return actor_base+id*actor_stride;
    }
    std::uint32_t Id(std::uint32_t a) const {
        if(a<=actor_base || (a-actor_base)%actor_stride)throw std::invalid_argument("Property actor address");
        const auto id=(a-actor_base)/actor_stride;
        if(!common.actors.Contains(id))throw std::invalid_argument("Retired Property actor");
        return id;
    }
    ICombatSceneModel& Model(std::uint32_t id) const {
        if(common.actors.Kind(id)==CombatActorKind::player)return common.actors.Player(id).Cache().CurrentSceneModel();
        return common.actors.Monster(id).ModelBinding().SceneModel();
    }
    static bool UsesCastMovement(std::uint32_t target) {return target==2u || target==4u;}
    bool Supported(const CombatPropertyRecord& r) const {
        if(r.ai_type>=6u)return false;
        if(r.target==0u || r.target==1u || r.target==3u)return true;
        return UsesCastMovement(r.target) && deps.hostile_effects &&
            (castByItem.at(r.id) || deps.projectile_resources);
    }
    bool CanPlayerUse(std::uint32_t item,std::uint32_t source) const {
        const auto* record=catalog.Find(item);
        return !closed && record && Supported(*record) && common.inventory->Count(item)>0 &&
            common.actors.Contains(source) && common.actors.Kind(source)==CombatActorKind::player;
    }

    bool CombatInactive() override {return common.system.ReadByte(common.system.Token()+516u)!=0u;}
    std::uint32_t Allocate(std::uint32_t bytes) override {
        if(bytes==sizeof(ParentImage) || bytes==pal4::CombatEndActionTask::kSize) {
            auto parent=std::make_unique<Parent>();
            const auto address=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&parent->image,1)));
            try{parents.emplace(address,std::move(parent));}catch(...){memory.UnmapBorrowed(address);throw;}
            return address;
        }
        if(!preparing)throw std::logic_error("Property child allocation outside preparation");
        auto child=std::make_unique<Child>();
        child->parent=preparing;
        switch(bytes) {
        case pal4::FaceTask::kSize:child->image.emplace<FaceImage>();break;
        case pal4::PropertyActionTask::kSize:child->image.emplace<DirectImage>();break;
        case pal4::CastPropertyActionTask::kSize:child->image.emplace<CastImage>();break;
        case pal4::ThrowPropertyActionTask::kSize:child->image.emplace<ThrowImage>();break;
        default:throw std::invalid_argument("Unsupported Property child allocation");
        }
        const auto address=std::visit([this](auto& image) {
            return memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&image,1)));
        },child->image);
        try{
            children.emplace(address,std::move(child));
            ParentAt(preparing).unlinked.push_back(address);
        }catch(...){
            memory.UnmapBorrowed(address);
            children.erase(address);
            throw;
        }
        return address;
    }
    void Free(std::uint32_t address) override {
        if(auto found=children.find(address);found!=children.end()) {
            std::erase(ParentAt(found->second->parent).unlinked,address);
            found->second->action.reset();
            found->second->projectile.reset();
            memory.UnmapBorrowed(address);
            children.erase(found);
            return;
        }
        if(!parents.contains(address))throw std::invalid_argument("Foreign Property allocation");
        memory.UnmapBorrowed(address);
        parents.erase(address);
    }
    void InitializeContainer(std::uint32_t a) override {(void)gom.Initialize(ParentAt(a-4u).image.container,0u);}
    void DestroyContainer(std::uint32_t a) override {(void)gom.Destroy(ParentAt(a-4u).image.container);}
    std::uint32_t ReadWord(std::uint32_t a) override {
        constexpr std::array<std::uint32_t,4> taskNames{0x8f9784u,0x8f97e8u,0x8f97fcu,0x8f9824u};
        for(const auto name:taskNames)if(a==name)return a;
        if(a==0x8f9838u)return 0u;
        return memory.ReadDword(a);
    }
    void WriteWord(std::uint32_t a,std::uint32_t v) override {memory.WriteDword(a,v);}
    void WriteByte(std::uint32_t a,std::uint8_t v) override {memory.WriteByte(a,v);}
    float ReadFloat(std::uint32_t a) override {return std::bit_cast<float>(memory.ReadDword(a));}
    void SetNameErrorFlag(std::uint32_t h,std::uint8_t flag) override {
        if(flag)throw std::invalid_argument("Property task name mode");
        CleanupName(h);
    }
    bool AllocateName(std::uint32_t h,std::uint32_t length,std::uint8_t) override {
        const auto text=memory.Allocate(length+1u);
        WriteWord(h+4u,text);
        WriteWord(h+8u,length);
        WriteWord(h+12u,length);
        return true;
    }
    void CopyName(std::uint32_t h,std::string_view name) override {
        const auto text=memory.ReadDword(h+4u);
        for(std::uint32_t i=0;i<name.size();++i)WriteByte(text+i,static_cast<std::uint8_t>(name[i]));
        WriteByte(text+static_cast<std::uint32_t>(name.size()),0u);
    }
    void CleanupName(std::uint32_t h) override {
        if(const auto text=memory.ReadDword(h+4u))(void)memory.Free(text);
        WriteWord(h+4u,0u);
        WriteWord(h+8u,0u);
        WriteWord(h+12u,0u);
    }
    void SetTextErrorFlag(std::uint32_t h,std::uint8_t flag) override {SetNameErrorFlag(h,flag);}
    std::uint32_t AllocateMemory(std::uint32_t bytes) override {return memory.Allocate(bytes);}
    std::uint32_t FreeMemory(std::uint32_t a) override {return memory.Free(a);}
    void CopyCString(std::uint32_t a,const char* source,std::uint32_t bytes) override {
        for(std::uint32_t i=0;i<bytes;++i)WriteByte(a+i,static_cast<std::uint8_t>(source[i]));
    }
    pal4::GomTaskBaseState& TaskAt(std::uint32_t a) override {
        if(const auto found=children.find(a);found!=children.end())
            return std::visit([](auto& image)->pal4::GomTaskBaseState&{return image.base;},found->second->image);
        if(a>=240u) {
            const auto found=children.find(a-240u);
            if(found!=children.end()) {
                if(auto* image=std::get_if<DirectImage>(&found->second->image))return image->embedded;
                if(auto* image=std::get_if<ThrowImage>(&found->second->image))return image->flight;
            }
        }
        if(a>=232u) {
            const auto found=children.find(a-232u);
            if(found!=children.end())if(auto* image=std::get_if<CastImage>(&found->second->image))return image->embedded;
        }
        if(a>=328u) {
            const auto found=children.find(a-328u);
            if(found!=children.end())if(auto* image=std::get_if<ThrowImage>(&found->second->image))return image->embedded;
        }
        throw std::invalid_argument("Foreign Property GOM child");
    }
    void ConstructBase(std::uint32_t a) override {(void)base.Construct(TaskAt(a));}
    void DestroyGenericBase(std::uint32_t a) override {(void)base.Destroy(TaskAt(a));}
    void DestroyCombatBase(std::uint32_t a) override {DestroyGenericBase(a);}
    void ConstructNameNode(std::uint32_t a) override {WriteWord(a,0xffffffffu);WriteWord(a+4u,0u);}
    void ResetNameNode(std::uint32_t a) override {
        // Original EffectHandle::ResetThunk only clears this borrowed pair;
        // it does not release the independently owned EffectPlayback effect.
        ConstructNameNode(a);
    }
    void DestroyEffectSlot(std::uint32_t a) override {
        if(memory.ReadDword(a+4u) || memory.ReadDword(a+12u))
            throw std::logic_error("Unreleased Property message effect slot");
    }
    void DestroyMessageBase(std::uint32_t a) override {
        for(unsigned i=0;i<5;++i)DestroyEffectSlot(a+96u+24u*i);
        CleanupName(a+64u);
        DestroyCombatBase(a);
    }
    void CleanupCastEmbedded(std::uint32_t a) override {
        ResetNameNode(a+72u);
        DestroyGenericBase(a);
    }
    void DestroyThrowProperty(std::uint32_t a) override {
        ChildAt(a-240u).projectile.reset();
        DestroyGenericBase(a);
    }
    void DeleteTask(std::uint32_t a,std::uint32_t flags) override {
        if(flags!=1u)throw std::invalid_argument("Property GOM deletion flags");
        Finish(a);
        const auto kind=TaskAt(a).vtable;
        if(kind==pal4::CastPropertyActionTask::kVtable) {
            ResetNameNode(a+312u);
            CleanupCastEmbedded(a+232u);
            DestroyMessageBase(a);
        } else if(kind==pal4::PropertyActionTask::kVtable) {
            ResetNameNode(a+312u);
            DestroyGenericBase(a+240u);
            ResetNameNode(a+232u);
            DestroyMessageBase(a);
        } else if(kind==pal4::ThrowPropertyActionTask::kVtable) {
            ResetNameNode(a+400u);
            DestroyGenericBase(a+328u);
            DestroyThrowProperty(a+240u);
            ResetNameNode(a+232u);
            DestroyMessageBase(a);
        } else {
            DestroyGenericBase(a);
        }
        Free(a);
    }

    std::uint32_t CreateChildTask(std::uint32_t factory) override {
        if(factory==pal4::StartAttackApproachFactory::kPrimaryVtable)return pal4::FaceTask::Create(*this);
        if(factory==pal4::UsePropertyChildFactories::kDirectVtable)return pal4::PropertyActionTask::Create(*this);
        if(factory==pal4::UsePropertyChildFactories::kCastVtable)return pal4::CastPropertyActionTask::Create(*this);
        if(factory==pal4::UsePropertyChildFactories::kThrowVtable && deps.projectile_resources)
            return pal4::ThrowPropertyActionTask::Create(*this);
        throw std::logic_error("Unsupported Property child factory");
    }
    void AddTaskAndInitialize(std::uint32_t container,std::uint32_t task,std::uint32_t text,
                              const std::array<std::uint32_t,3>& timing) override {
        if(!preparing || container!=preparing+4u)throw std::invalid_argument("Foreign Property task container");
        auto& parent=ParentAt(preparing);
        const auto found=std::find(parent.unlinked.begin(),parent.unlinked.end(),task);
        if(found==parent.unlinked.end())throw std::invalid_argument("Foreign unlinked Property child");
        const auto name=std::find_if(pal4::CombatActionTaskNames::kBindings.begin(),pal4::CombatActionTaskNames::kBindings.end(),
            [text](const auto& binding){return text==binding.buffer || text==binding.buffer+4u;});
        const std::string value=name==pal4::CombatActionTaskNames::kBindings.end()?"":std::string(name->text);
        (void)gom.AddTaskAndInitialize(parent.image.container,container,TaskAt(task),task,value.c_str(),
            {timing[0],std::bit_cast<float>(timing[1]),std::bit_cast<float>(timing[2])});
        parent.unlinked.erase(found);
    }
    bool IsWaitComplete(std::uint32_t a) override {return base.IsWaitComplete(TaskAt(a));}
    bool IsDurationComplete(std::uint32_t a) override {
        auto& child=ChildAt(a);
        return child.action?child.action->Complete():pal4::GomTaskBase::IsDurationComplete(TaskAt(a));
    }
    void BeginRun(std::uint32_t a) override {
        const auto type=TaskAt(a).vtable;
        if(type==pal4::FaceTask::kVtable){(void)pal4::FaceTask::Process(a,*this);return;}
        auto& child=ChildAt(a);
        auto& parent=ParentAt(child.parent);
        if(!parent.record || child.action)throw std::logic_error("Property child startup identity");
        auto kind=CombatPropertyLiveChild::Kind::direct;
        if(type==pal4::CastPropertyActionTask::kVtable)kind=CombatPropertyLiveChild::Kind::cast;
        if(type==pal4::ThrowPropertyActionTask::kVtable) {
            if(!deps.projectile_resources)throw std::logic_error("Throw Property projectile source was retired");
            child.projectile=std::make_unique<CombatPropertyThrowProjectile>(common,memory,*deps.projectile_resources,
                a+240u,parent.record->Address());
            kind=CombatPropertyLiveChild::Kind::throwing;
        }
        auto action=std::make_unique<CombatPropertyLiveChild>(common,deps.stats,memory,a,parent.record->Address(),parent.data,
            Id(ReadWord(child.parent+44u)),Id(ReadWord(child.parent+48u)),kind,
            child.projectile?&child.projectile->Runtime():nullptr);
        action->Start();
        child.action=std::move(action);
    }
    void Tick(std::uint32_t a,float delta) override {
        if(auto& action=ChildAt(a).action)action->Update(delta);
    }
    void Finish(std::uint32_t a) override {
        if(auto& action=ChildAt(a).action) {
            action->Stop(TaskAt(a).context);
            action.reset();
        }
    }

    pal4::ActorDirectionVector ChildPosition(std::uint32_t actor) override {
        const auto p=Model(Id(actor)).View().position;
        return {p[0],p[1],p[2]};
    }
    std::array<std::uint32_t,3> ActorChildPosition(std::uint32_t actor) override {
        return std::bit_cast<std::array<std::uint32_t,3>>(Model(Id(actor)).View().position);
    }
    std::array<std::uint32_t,3> ActorTargetPosition(std::uint32_t actor) override {
        return std::bit_cast<std::array<std::uint32_t,3>>(pal4::NativeCombatFixedPosition(common.actors.Kind(Id(actor))==CombatActorKind::player));
    }
    std::uint32_t PropertyMovementMode(std::uint32_t record) override {return memory.ReadDword(record+12u);}
    void SetApproachTaskTarget(std::uint32_t child,std::uint32_t source,const std::array<std::uint32_t,3>& position) override {
        // RunTask::SetTarget is also used to fill the shared FaceTask operand layout.
        WriteWord(child+72u,source);
        for(unsigned i=0;i<position.size();++i)WriteWord(child+60u+4u*i,position[i]);
    }
    void Normalize(pal4::ActorDirectionVector& direction) override {
        std::array<float,3> v{direction.x,direction.y,direction.z};
        (void)rw_math::Normalize(v,v);
        direction={v[0],v[1],v[2]};
    }
    double AngleRadians(float cosine) override {return std::acos(static_cast<double>(cosine));}
    void SetPosition(std::uint32_t actor,std::uint32_t pos,std::uint32_t mode) override {
        if(mode)throw std::invalid_argument("Property Face position mode");
        Model(Id(actor)).SetPosition({ReadFloat(pos),ReadFloat(pos+4u),ReadFloat(pos+8u)});
    }
    void SetFacing(std::uint32_t actor,const pal4::ActorDirectionVector& v,std::uint32_t mode) override {
        if(mode)throw std::invalid_argument("Property Face rotation mode");
        Model(Id(actor)).SetRotationDegrees({v.x,v.y,v.z});
    }
    void SetPrepareState(std::uint32_t,std::uint32_t) override {throw std::logic_error("Property Face has no prepare-state operation");}
    std::uint32_t AssignChildText(std::uint32_t header,std::uint32_t source) override {
        if(source!=0x8fa2f8u && source!=0x8fa2e8u)throw std::invalid_argument("Property animation text source");
        CleanupName(header);
        (void)AllocateName(header,3u,1u);
        CopyName(header,source==0x8fa2f8u?"z08":"z09");
        return header;
    }
    std::uint32_t SetThrowPropertyTargets(std::uint32_t task,std::uint32_t source,std::uint32_t target,std::uint32_t record) override {
        const auto child=task-240u;
        if(!std::holds_alternative<ThrowImage>(ChildAt(child).image))
            throw std::invalid_argument("Throw Property operands require its original child");
        WriteWord(task+60u,source);
        WriteWord(task+64u,target);
        WriteWord(task+68u,record);
        return pal4::UsePropertyTask::SetActorsAndProperty(child+328u,source,target,record,*this);
    }
    void NotifySource(std::uint32_t actor) override {
        if(ReadWord(preparing)==pal4::CombatEndActionTask::kVtable)common.actions.EndAction(Id(actor),common.refresh_motion);
        else common.actions.StartAction(Id(actor));
    }
    bool SourceStateThree(std::uint32_t source) override {return common.state_queries.SecondaryState(Id(source))==3u;}
    std::uint32_t ProcessDead(std::uint32_t a,std::uint32_t b) override {return common.create_dead(Id(a),Id(b));}
    std::uint8_t RegisterActorEvent(std::uint32_t a) override {return static_cast<std::uint8_t>(common.register_task(a));}
    bool TryCreateDeadWithEndAction(std::uint32_t a,std::uint32_t b,std::uint32_t& result) override {
        const auto dead=ProcessDead(a,b);
        if(!dead)throw std::bad_alloc();
        std::uint32_t next{};
        try{
            next=pal4::CombatEndActionFactory::Create(a,*this);
            if(!next)throw std::bad_alloc();
            ParentAt(next).source=common.actors.Retain(Id(a));
            common.attach_dead(dead,next,owner);
        }catch(...){
            if(next)Cancel(next);
            common.cancel_dead(dead);
            throw;
        }
        result=dead;
        return true;
    }
    void Cancel(std::uint32_t a) {
        auto& parent=ParentAt(a);
        while(!parent.unlinked.empty())DeleteTask(parent.unlinked.back(),1u);
        DestroyContainer(a+4u);
        CleanupName(a+20u);
        Free(a);
    }
};

CombatPropertyActions::CombatPropertyActions(CombatPropertyActionDependencies d)
    :impl_(std::make_unique<Impl>(*this,std::move(d))) {impl_->common.queue.BindDomain(*this);}
CombatViewAction CombatPropertyActions::ViewAction(std::uint32_t task) const {
    const auto& p=*impl_;
    if (!p.parents.contains(task)) return {};
    const auto kind=p.ParentAt(task).image.vtable;
    if (kind==pal4::CombatEndActionTask::kVtable) return {};
    return {"item","perform",p.Id(p.memory.ReadDword(task+48u))};
}
CombatPropertyActions::~CombatPropertyActions(){try{Close();}catch(...){std::terminate();}}
void CombatPropertyActions::Close() {
    auto& p=*impl_;
    if(p.closed)return;
    if(!p.parents.empty() || !p.children.empty())throw std::logic_error("Property tasks remain live");
    p.common.queue.UnbindDomain(*this);
    p.closed=true;
}
const CombatPropertyRecord* CombatPropertyActions::Record(std::uint32_t item) const noexcept {return impl_->catalog.Find(item);}
bool CombatPropertyActions::Supports(std::uint32_t item) const {
    const auto* record=Record(item);
    return !impl_->closed && record && impl_->Supported(*record);
}
bool CombatPropertyActions::CanPlayerUse(std::uint32_t item,std::uint32_t source) const {return impl_->CanPlayerUse(item,source);}
std::uint32_t CombatPropertyActions::Create(std::uint32_t item,std::uint32_t source,std::uint32_t target) {
    auto& p=*impl_;
    if(p.CombatInactive())throw std::logic_error("Quick Property task is not bound");
    const auto* record=Record(item);
    if(!CanPlayerUse(item,source) || !p.common.actors.Contains(target))return 0u;
    const bool hostile=p.common.actors.Kind(target)!=p.common.actors.Kind(source);
    if(hostile!=p.UsesCastMovement(record->target))return 0u;
    auto sourceLease=p.common.actors.Retain(source),targetLease=p.common.actors.Retain(target);
    auto image=std::make_unique<CombatPropertyRecordImage>(p.memory,p.deps.database.property_table,item);
    const auto a=pal4::CombatUsePropertyActionFactory::Create(image->Address(),p.Address(source),p.Address(target),p);
    if(!a)return 0u;
    auto& parent=p.ParentAt(a);
    parent.source=std::move(sourceLease);
    parent.target=std::move(targetLease);
    parent.record=std::move(image);
    parent.data=*record;
    return a;
}
void CombatPropertyActions::Discard(std::uint32_t a) {
    if(impl_->common.queue.Contains(a))throw std::logic_error("Property task has already been published");
    impl_->Cancel(a);
}
std::string_view CombatPropertyActions::Name(std::uint32_t a) {
    const auto& parent=impl_->ParentAt(a);
    return parent.image.vtable==pal4::CombatEndActionTask::kVtable?"EndAction":"UseProperty";
}
bool CombatPropertyActions::OwnsRecord(std::uint32_t record)const noexcept{
    if(!record || impl_->closed)return false;
    for(const auto& [task,parent]:impl_->parents){(void)task;if(parent->record && parent->record->Address()==record)return true;}
    return false;
}
bool CombatPropertyActions::Owns(std::uint32_t a) const noexcept {return impl_->parents.contains(a);}
bool CombatPropertyActions::Ready(std::uint32_t a) const {return impl_->ParentAt(a).image.container.ready!=0u;}
bool CombatPropertyActions::Enabled(std::uint32_t a) const {(void)impl_->ParentAt(a);return impl_->memory.ReadByte(a+40u)!=0u;}
void CombatPropertyActions::SetEnabled(std::uint32_t a,bool v) {(void)impl_->ParentAt(a);impl_->WriteByte(a+40u,v?1u:0u);}
std::uint32_t CombatPropertyActions::Identity(std::uint32_t a) const {(void)impl_->ParentAt(a);return impl_->Id(impl_->ReadWord(a+44u));}
bool CombatPropertyActions::Processed(std::uint32_t a) const {(void)impl_->ParentAt(a);return true;}
void CombatPropertyActions::Prepare(std::uint32_t a) {
    auto& p=*impl_;
    auto& parent=p.ParentAt(a);
    if(parent.phase!=Impl::Phase::cold || p.preparing)throw std::logic_error("Property preparation requires a cold task");
    parent.phase=Impl::Phase::preparing;
    p.preparing=a;
    struct Reset {std::uint32_t& preparing;~Reset(){preparing=0;}} reset{p.preparing};
    if(parent.image.vtable==pal4::CombatEndActionTask::kVtable)(void)pal4::CombatEndActionTask::Start(a,p);
    else if(!pal4::UsePropertySequenceTask::Start(a,p))throw std::runtime_error("Property sequence did not create its child");
    parent.phase=Impl::Phase::prepared;
}
void CombatPropertyActions::BeginWaiting(std::uint32_t a) {
    auto& p=*impl_;
    auto& parent=p.ParentAt(a);
    if(parent.phase!=Impl::Phase::prepared)throw std::logic_error("Property task is not prepared");
    (void)p.gom.BeginWaiting(parent.image.container);
    parent.phase=Impl::Phase::waiting;
}
void CombatPropertyActions::Update(std::uint32_t a,float dt) {
    auto& p=*impl_;
    auto& parent=p.ParentAt(a);
    if(parent.phase!=Impl::Phase::waiting)throw std::logic_error("Property task is not waiting");
    (void)p.gom.Update(parent.image.container,dt);
}
void CombatPropertyActions::Stop(std::uint32_t a){(void)impl_->ParentAt(a);}
std::uint32_t CombatPropertyActions::ResultEvent(std::uint32_t a) {
    auto& p=*impl_;
    auto& parent=p.ParentAt(a);
    if(parent.phase!=Impl::Phase::waiting || !parent.image.container.ready || parent.resultTaken)
        throw std::logic_error("Property task result is unavailable");
    const auto next=parent.image.vtable==pal4::CombatEndActionTask::kVtable?0u:
        pal4::UsePropertySequenceTask::CreateNext(a,p);
    if(next && p.parents.contains(next)) {
        try {p.ParentAt(next).source=p.common.actors.Retain(p.Id(p.ReadWord(a+44u)));}
        catch(...) {p.Cancel(next);throw;}
    }
    parent.resultTaken=true;
    return next;
}
void CombatPropertyActions::Cancel(std::uint32_t a){impl_->Cancel(a);}
}
