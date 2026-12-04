#include "core/base/frame_profile.h"
#include "core/scene/scene_npcs.h"
#include "core/scene/scene_object_resource.h"
#include "core/scene/arena.h"
#include "core/scene/collision_surface.h"
#include "core/scripting/script_entity_callbacks.h"
#include "core/scene/game_arena_script_character_callbacks.h"
#include "core/scene/game_arena_npc_item_callbacks.h"
#include "core/objects/base_object_activity.h"
#include "core/objects/base_object_property_callbacks.h"
#include "core/scene/collision_actor.h"
#include "core/characters/npc_manager_closest_finder.h"
#include "core/math/game_vector_math.h"
#include "core/resources/game_resource_frame_view.h"
#include <numeric>
#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <ostream>
#include <stdexcept>
#include <exception>
#include <set>
namespace pal4::portable {
namespace {void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}}
struct SceneNpcs::Impl final:pal4::IScriptNpcVisibilityRuntime,pal4::IGameArenaScriptCharacterRuntime,
    pal4::IGameArenaNpcItemRuntime,pal4::IBaseObjectPropertyCallbacksRuntime,pal4::ICollisionActorPlacementRuntime {
    struct Object {pal4::BaseObjectState base;pal4::CollisionActorState collision;
        std::shared_ptr<SceneObjectResource> resource;std::optional<ActorRuntimeState> graphics_state;
        std::optional<ActorShadowBindingRuntimeState> shadow_state;
        std::unique_ptr<ActorPlayback> playback;unsigned enters{},leaves{},samples{};double pose_checksum{};float sample_time{};};
    const ArenaResources& arena;CollisionSurface surface;std::vector<SceneNpcState> states;std::vector<Object> objects;
    std::vector<std::size_t> name_order;
    bool script_motion_bound{};unsigned calls{},matched{},updates{};std::size_t current{};
    bool graphics_suspended{},graphics_transition{},complete_graphics_suspended{};unsigned operations{};
    std::weak_ptr<SceneNpcGraphicsResume::Data> pending_resume;
    void RequireRunning()const{Require(!graphics_suspended&&!graphics_transition,"NPC gameplay is frozen for graphics retirement");}
    struct Operation {
        Impl& owner;explicit Operation(Impl& s):owner(s){s.RequireRunning();++s.operations;}
        ~Operation(){--owner.operations;}
    };
    struct GraphicsTransition {
        Impl& owner;bool active{true};explicit GraphicsTransition(Impl& s):owner(s){Require(!s.operations&&!s.graphics_transition,"graphics transition during NPC operation");s.graphics_transition=true;}
        ~GraphicsTransition(){if(active)owner.graphics_transition=false;}
    };
    static constexpr std::uint32_t world=0x2000,manager=0x3000,adapter=0x4000,tree=0x5000;
    explicit Impl(const ArenaResources& a):arena(a),surface(a.collision.floor){}
    ~Impl(){for(auto& o:objects)if(o.resource&&!o.resource->GraphicsRetired())o.resource->LeaveWorld();}
    static std::uint32_t Handle(std::size_t i){return 0x100000+static_cast<std::uint32_t>(i)*0x1000;}
    std::size_t Index(std::uint32_t value) const {Require(value>=0x100000,"invalid NPC handle");const auto i=(value-0x100000)/0x1000;Require(i<states.size(),"NPC handle outside collection");return i;}
    std::size_t Clump(std::uint32_t value) const {Require(value>=0x10000 && value-0x10000<states.size(),"invalid NPC clump");return value-0x10000;}
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==world+48)return 1;
        if(address==world+16)return 0x6000;
        if(address==world+404)return surface.Size()?tree:0;
        if(address==adapter)return adapter+4;
        const auto i=Index(address);const auto offset=address-Handle(i);
        Require(offset<pal4::BaseObjectState::kSize && offset%4==0,"invalid NPC field");return objects[i].base.Read(offset);
    }
    std::uint32_t NpcManager() override{return manager;}
    std::uint32_t FindNpc(std::uint32_t owner,std::string_view name) override {
        Require(owner==manager,"invalid NPC manager");for(std::size_t i=0;i<states.size();++i)if(states[i].name==name)return Handle(i);return 0;
    }
    std::uint32_t ArenaManager() override{return world;}
    void SetStateFlag(std::uint32_t npc,std::uint32_t value) override {
        const auto i=Index(npc);(void)pal4::BaseObjectActivity::SetStateFlag(objects[i].base,value);states[i].active=value;
    }
    std::uint32_t LeaveNpcScript(std::uint32_t owner,std::uint32_t npc) override {
        Require(owner==world,"invalid NPC leave arena");++objects[Index(npc)].leaves;
        return pal4::GameArenaScriptCharacterCallbacks::LeaveWithVirtual68(owner,npc,*this);
    }
    std::uint32_t EnterNpcScript(std::uint32_t owner,std::uint32_t npc) override {
        Require(owner==world,"invalid NPC enter arena");++objects[Index(npc)].enters;
        try{return pal4::GameArenaScriptCharacterCallbacks::Enter(owner,npc,*this);}
        catch(...){(void)pal4::GameArenaScriptCharacterCallbacks::LeaveWithVirtual68(owner,npc,*this);throw;}
    }
    std::uint32_t Call(pal4::GameArenaScriptCharacterCall operation,std::initializer_list<std::uint32_t> args) override {
        using Op=pal4::GameArenaScriptCharacterCall;
        const auto at=[&](std::size_t n){Require(n<args.size(),"NPC callback argument missing");return *(args.begin()+n);};
        if(operation==Op::GetMovementAdapter)return adapter;
        if(operation==Op::GetCharacterProperty)return static_cast<std::uint32_t>(surface.Size());
        if(operation==Op::AddClump || operation==Op::RemoveClump){
            Require(at(0)==world,"invalid NPC world");const auto i=Clump(at(1));
            if(auto& resource=objects[i].resource){if(operation==Op::AddClump)resource->EnterWorld();else resource->LeaveWorld();}
            states[i].world_attached=operation==Op::AddClump;return at(1);
        }
        if(operation==Op::SetClumpProperties || operation==Op::SetClumpRenderCallback){Require(at(0)==adapter+4,"invalid NPC movement adapter");auto& s=states[Clump(at(1))];s.movement_registered=operation==Op::SetClumpProperties;return at(1);}
        if(operation==Op::ProcessClumpAtomics || operation==Op::ProcessAtomics || operation==Op::ProcessAtomicsFinal || operation==Op::ResetAtomicCallbacks || operation==Op::ResetMaterialCallbacks || operation==Op::ProcessClumpAtomicsWrapper){
            const auto index=Clump(at(0));auto& s=states[index];
            if(operation==Op::ProcessClumpAtomics)s.geometry_bound=true;
            if(operation==Op::ProcessAtomics)s.material_bound=true;
            if(operation==Op::ProcessAtomicsFinal){if(auto& resource=objects[index].resource)resource->SetFrustumCallbacks(true);s.render_bound=true;}
            if(operation==Op::ResetAtomicCallbacks){if(auto& resource=objects[index].resource)resource->SetFrustumCallbacks(false);s.render_bound=false;}
            if(operation==Op::ResetMaterialCallbacks)s.material_bound=false;
            if(operation==Op::ProcessClumpAtomicsWrapper)s.geometry_bound=false;
            return at(0);
        }
        const auto i=Index(at(0));auto& s=states[i];auto& o=objects[i];current=i;
        switch(operation){
        case Op::SetAnimationFlag:Require(at(0)==Handle(i)+0x170 && at(1)==1,"invalid NPC animation flag");if(o.playback)o.playback->SetRestart(true);return 1;
        case Op::RenderCamera:{Require(at(1)==1 && at(2)==0x6000,"invalid NPC render camera");const auto result=o.resource?o.resource->SetShadowEnabled(true):0;s.camera_registered=result!=0;return result;}
        case Op::CleanupCamera:if(o.resource)(void)o.resource->SetShadowEnabled(false);s.camera_registered=false;return 1;
        case Op::GetObjectProperty:return GetProperty(o.base,0x564);
        case Op::SetStateFlag:SetStateFlag(at(0),at(1));return at(1);
        // 未创建武器/附着特效的对象没有这些拥有者；有拥有者时禁止静默略过。
        case Op::CleanupObject:for(auto offset:{0x518u,0x51cu,0x22cu,0x39cu})Require(o.base.Read(offset)==0,"NPC weapon cleanup is not bound");return 0;
        case Op::Virtual68:Require(o.base.Read(0x534)==0,"NPC attached effect cleanup is not bound");return 0;
        case Op::Virtual76:Require(o.base.Read(0x53c)==0,"NPC rotated effect cleanup is not bound");return 0;
        case Op::Virtual72:Require(o.base.Read(0x530)==0,"NPC attached effect setup is not bound");return 0;
        case Op::InitializeProperties:Require(at(1)==tree,"invalid NPC collision tree");return pal4::BaseObjectPropertyCallbacks::Initialize(o.base,tree,*this);
        default:throw std::logic_error("NPC scene operation is not bound");
        }
    }
    std::uint32_t Call(pal4::GameArenaNpcItemCall operation,std::initializer_list<std::uint32_t> args) override {
        using Initial=pal4::GameArenaNpcItemCall;using Script=pal4::GameArenaScriptCharacterCall;
        // 两个已有回调枚举顺序相同，但显式映射以保留各自接口。
        switch(operation){
#define NPC_FORWARD(name) case Initial::name:return Call(Script::name,args)
        NPC_FORWARD(AddClump);NPC_FORWARD(GetMovementAdapter);NPC_FORWARD(SetClumpProperties);NPC_FORWARD(SetAnimationFlag);
        NPC_FORWARD(RenderCamera);NPC_FORWARD(Virtual72);NPC_FORWARD(ProcessClumpAtomics);NPC_FORWARD(ProcessAtomics);NPC_FORWARD(ProcessAtomicsFinal);
        NPC_FORWARD(GetCharacterProperty);NPC_FORWARD(InitializeProperties);
#undef NPC_FORWARD
        default:throw std::logic_error("initial NPC operation is not bound");
        }
    }
    std::uint32_t GetProperty(pal4::BaseObjectState&,std::uint32_t offset) override {Require(offset==0x564,"invalid NPC collision offset");states[current].collision_bound=false;return pal4::CollisionActor::ClearBinding(objects[current].collision);}
    void RegisterCountCallback(pal4::BaseObjectState&,std::uint32_t) override{(void)pal4::CollisionActor::SetPathCallback(objects[current].collision,0x444320);}
    void RegisterByIndexCallback(pal4::BaseObjectState&,std::uint32_t) override{(void)pal4::CollisionActor::SetMovementCallback(objects[current].collision,0x444330);}
    void RegisterByIdCallback(pal4::BaseObjectState&,std::uint32_t) override{(void)pal4::CollisionActor::SetOutputCallback(objects[current].collision,0x7e1840);}
    void RegisterActiveCallback(pal4::BaseObjectState&,std::uint32_t) override{(void)pal4::CollisionActor::SetCallback108(objects[current].collision,0x444390);}
    std::uint32_t SetInitialProperty(pal4::BaseObjectState&,std::uint32_t offset,std::uint32_t owner,std::uint32_t radius,const std::array<std::uint32_t,3>& position,std::uint32_t face,std::uint32_t property) override {
        Require(offset==0x564 && owner==tree,"invalid NPC collision binding");const auto result=pal4::CollisionActor::Place(objects[current].collision,Handle(current)+offset,owner,radius,{std::bit_cast<float>(position[0]),std::bit_cast<float>(position[1]),std::bit_cast<float>(position[2])},face,property,*this);
        states[current].collision_bound=true;return result;
    }
    std::uint32_t SelectFace(std::uint32_t owner,const pal4::D3dTriangleVector3& point) override{Require(owner==tree,"invalid NPC collision selector");return surface.Select({point.x,point.y,point.z});}
    pal4::D3dTriangleVector3 Project(std::uint32_t owner,std::uint32_t face,const pal4::D3dTriangleVector3& point) override{Require(owner==tree,"invalid NPC projection owner");const auto p=surface.Project(face,{point.x,point.y,point.z});return {p[0],p[1],p[2]};}
};
struct SceneNpcGraphicsResume::Data {
    struct Prepared {std::shared_ptr<RestoredSceneObjectResource> resource;ActorPoseConsumer animation;};
    SceneNpcs::Impl* owner{};
    std::vector<Prepared> next;
    bool complete{},validated{},committed{};
    void Abort()noexcept{
        if(!owner)return;
        // Keep the real CPU prefix alive and frozen until every candidate has
        // returned its newly issued shadow identities and producer leases.
        next.clear();owner->pending_resume.reset();owner->graphics_transition=false;owner=nullptr;validated=false;
    }
    ~Data(){Abort();}
    void ValidateResource(std::size_t i,const std::shared_ptr<RestoredSceneObjectResource>& resource)const{
        const auto& s=*owner;
        Require(resource&&resource->PreparedForResume(),"NPC restore factory returned no prepared resource");
        if(complete){
            Require(resource->UsesCanonicalResource(std::span(s.objects[i].base.words).first<92>()),"NPC complete candidate borrows a different canonical allocation");
            Require(resource->ActorUvAbsenceVerified()==s.objects[i].resource->ActorUvAbsenceVerified(),"NPC complete candidate changed UV ownership policy");
            Require(resource->CaptureGraphicsStateWithShadow()==SceneObjectGraphicsRuntimeState{*s.objects[i].graphics_state,s.objects[i].shadow_state},"NPC restored main/shadow state differs from checkpoint");
        }else Require(resource->CaptureGraphicsState()==*s.objects[i].graphics_state,"NPC restored native state differs from checkpoint");
        Require(std::bit_cast<std::array<std::uint32_t,16>>(resource->Model())==std::bit_cast<std::array<std::uint32_t,16>>(s.objects[i].resource->Model()),"NPC restored model differs from cached root");
        Require(bool(resource->WorldHandle().value)==s.states[i].world_attached,"NPC restored world entry differs from game state");
        Require(!s.objects[i].playback||s.objects[i].playback->CanRebindPoseConsumer(),"NPC producer changed during restore preparation");
    }
    void Validate(){
        validated=false;
        Require(owner&&!committed&&owner->graphics_suspended&&owner->graphics_transition&&owner->complete_graphics_suspended==complete,"NPC prepared resume is cancelled, committed or has a different owner phase");
        auto& s=*owner;Require(s.pending_resume.lock().get()==this&&next.size()==s.objects.size(),"NPC prepared resume owner changed");
        for(std::size_t i=0;i<next.size();++i){
            const auto& original=s.objects[i];
            Require(bool(next[i].resource)==bool(original.resource),"NPC prepared collection shape changed");
            if(next[i].resource){
                Require(original.resource->GraphicsRetired()&&original.graphics_state.has_value(),"NPC prepared resume lost its original checkpoint");
                ValidateResource(i,next[i].resource);
                Require(!original.playback||bool(next[i].animation),"NPC prepared resume lost actual animation consumer");
            }
        }
        validated=true;
    }
};
SceneNpcGraphicsResume::SceneNpcGraphicsResume(std::shared_ptr<Data> data)noexcept:data_(std::move(data)){}
SceneNpcGraphicsResume::~SceneNpcGraphicsResume()=default;
void SceneNpcGraphicsResume::Validate(){data_->Validate();}
bool SceneNpcGraphicsResume::Committed()const noexcept{return data_->committed;}
void SceneNpcGraphicsResume::Commit(){Validate();CommitValidated();}
void SceneNpcGraphicsResume::CommitValidated()noexcept{
    auto& d=*data_;
    if(!d.owner||!d.validated||d.committed)std::terminate();
    auto& s=*d.owner;
    if(!s.graphics_suspended||!s.graphics_transition||s.pending_resume.lock().get()!=&d)std::terminate();
    // No allocation, native synchronization, user callback or game event may
    // occur between final validation and publishing these prepared producers.
    for(std::size_t i=0;i<d.next.size();++i)if(const auto& p=d.next[i];p.resource){
        if(!p.resource->PreparedForResume()||(s.objects[i].playback&&(!p.animation||!s.objects[i].playback->CanRebindPoseConsumer())))std::terminate();
    }
    for(std::size_t i=0;i<d.next.size();++i)if(auto& p=d.next[i];p.resource){
        if(s.objects[i].playback)s.objects[i].playback->RebindPoseConsumer(std::move(p.animation));
        p.resource->CommitResume();s.objects[i].resource=std::move(p.resource);s.objects[i].graphics_state.reset();s.objects[i].shadow_state.reset();
    }
    s.graphics_suspended=false;s.complete_graphics_suspended=false;s.pending_resume.reset();s.graphics_transition=false;
    d.committed=true;d.validated=false;d.owner=nullptr;
}
SceneNpcs::SceneNpcs(const ArenaResources& arena,ActorMemberReader read,NpcPoseConsumerFactory pose_factory,
                     NpcSceneResourceFactory resource_factory,std::uint32_t resource_mode):impl_(std::make_unique<Impl>(arena)) {
    auto& s=*impl_;Require(arena.catalog.npcs.size()<=65535 && bool(read),"invalid NPC resources");s.states.resize(arena.catalog.npcs.size());s.objects.resize(s.states.size());
    Require(!pose_factory||!resource_factory,"NPC cannot borrow separate pose and world resource factories");
    Require(resource_mode<=1,"unsupported NPC resource submission mode");
    std::set<const void*> resources;
    for(std::size_t i=0;i<s.states.size();++i){const auto& source=arena.catalog.npcs[i];auto& state=s.states[i];auto& object=s.objects[i];
        state.name=source.name;state.resource=source.resource;state.position=source.position;state.rotation=source.rotation;
        GameResourceFrameView(std::span(object.base.words).first<92>()).Construct();
        object.base.Write(0x14,0x10000+static_cast<std::uint32_t>(i));
        // Original43C650 passes1 through43C960/4427C0 into resource+18.
        // This is the explicit/frustum draw mode, not a secondary Clump field.
        state.resource_mode=resource_mode;object.base.Write(0x18,resource_mode);
        const auto found=std::find_if(arena.actors.begin(),arena.actors.end(),[&](const auto& a){return !a.gob_type && a.name==source.name;});Require(found!=arena.actors.end(),"NPC model is missing");state.actor=static_cast<std::size_t>(found-arena.actors.begin());
        if(!resource_factory){const auto bounds=ActorBindSphere(found->actor);Require(bounds.has_value(),"NPC bounds are missing");object.base.Write(0xdc,std::bit_cast<std::uint32_t>((*bounds)[3]));}
        s.SetStateFlag(Impl::Handle(i),source.flags[0]);
        if(resource_factory){
            object.resource=resource_factory(i,state,found->actor);
            Require(bool(object.resource)&&resources.insert(object.resource.get()).second,"NPC factory returned no resource or shared another NPC's resource");
            Require(!object.resource->GraphicsRetired()&&!object.resource->WorldHandle().value,"NPC factory returned an already entered or retired resource");
        }
        // Original NPC construction sets position/rotation before selecting
        // the record's default action (43C960). Do not reorder a root event
        // after HAnim updates merely because the numeric model is unchanged.
        if(object.resource){
            object.resource->InitializeActorResource(std::span(object.base.words).first<92>());
            object.resource->SetActorPosition(state.position);
            object.resource->SetActorRotation(state.rotation);
        }
        if(!found->actor.clips.empty()){
            auto consumer=object.resource?object.resource->AnimationConsumer():pose_factory?pose_factory(state.actor,found->actor):ActorPoseConsumer{};
            Require((!pose_factory&&!resource_factory)||bool(consumer),"NPC pose factory returned no consumer");
            object.playback=std::make_unique<ActorPlayback>(found->actor,source.resource,read,ActorMessageCallback{},false,ActorClipLoader{},std::move(consumer));
            if(!found->animation.empty())Require(object.playback->Select(found->animation),"NPC default animation is missing");
        }
        s.current=i;(void)pal4::GameArenaNpcItemCallbacks::EnterNpc(Impl::Handle(i),Impl::world,s);
    }
    s.name_order.resize(s.states.size());std::iota(s.name_order.begin(),s.name_order.end(),0);
    std::sort(s.name_order.begin(),s.name_order.end(),[&](auto a,auto b){return s.states[a].name<s.states[b].name;});
}
SceneNpcs::~SceneNpcs(){if(auto pending=impl_->pending_resume.lock())pending->Abort();}
bool SceneNpcs::FrustumCollisionAllowed(std::size_t index)const{
    impl_->RequireRunning();const auto& resource=impl_->objects.at(index).resource;
    Require(bool(resource),"NPC frustum query requires its actual graphics resource");return resource->FrustumCollisionAllowed();
}
bool SceneNpcs::CanSuspendGraphics()const noexcept{
    return CanSuspendGraphicsImpl(false);
}
bool SceneNpcs::CanSuspendGraphicsWithShadows()const noexcept{return CanSuspendGraphicsImpl(true);}
bool SceneNpcs::CanSuspendGraphicsImpl(bool complete)const noexcept{
    const auto& s=*impl_;if(s.operations||s.graphics_transition)return false;if(s.graphics_suspended)return s.complete_graphics_suspended==complete;
    try{return std::all_of(s.objects.begin(),s.objects.end(),[complete](const auto& o){
        if(o.playback&&o.playback->PoseConsumerRequired()&&!o.playback->PoseConsumerDetached()&&!o.playback->CanDetachPoseConsumer())return false;
        const auto borrowers=o.playback&&!o.playback->PoseConsumerDetached()?1u:0u;
        return !o.resource||(complete?o.resource->CanRetireGraphicsWithShadow(borrowers):o.resource->CanRetireGraphics(borrowers));
    });}catch(...){return false;}
}
void SceneNpcs::SuspendGraphics(){
    SuspendGraphicsImpl(false);
}
void SceneNpcs::SuspendGraphicsWithShadows(){SuspendGraphicsImpl(true);}
void SceneNpcs::SuspendGraphicsImpl(bool complete){
    auto& s=*impl_;Impl::GraphicsTransition transition(s);
    Require(!s.graphics_suspended||s.complete_graphics_suspended==complete,"NPC retirement retry changed checkpoint scope");
    for(const auto& o:s.objects)Require(!o.playback||!o.playback->PoseConsumerRequired()||o.playback->PoseConsumerDetached()||o.playback->CanDetachPoseConsumer(),"NPC animation cannot retire during an operation");
    std::vector<std::optional<SceneObjectGraphicsRuntimeState>> saved(s.objects.size());
    for(std::size_t i=0;i<s.objects.size();++i)if(const auto& o=s.objects[i];o.resource&&!o.resource->GraphicsRetired()){
        const auto borrowers=o.playback&&!o.playback->PoseConsumerDetached()?1u:0u;
        Require(complete?o.resource->CanRetireGraphicsWithShadow(borrowers):o.resource->CanRetireGraphics(borrowers),"NPC world resource cannot retire with external borrowers");
        if(!o.graphics_state)saved[i]=complete?o.resource->CaptureGraphicsStateWithShadow():SceneObjectGraphicsRuntimeState{o.resource->CaptureGraphicsState(),{}};
    }
    for(std::size_t i=0;i<saved.size();++i)if(saved[i]){s.objects[i].graphics_state=std::move(saved[i]->actor);s.objects[i].shadow_state=std::move(saved[i]->shadow);}
    // Freeze before the first detach/retire. An allocation failure while removing
    // a world entry must remain retryable without unfreezing partially retired
    // producers or overwriting the original native checkpoint.
    s.graphics_suspended=true;s.complete_graphics_suspended=complete;
    for(auto& o:s.objects)if(o.playback&&o.playback->PoseConsumerRequired()&&!o.playback->PoseConsumerDetached())o.playback->DetachPoseConsumer();
    for(auto& o:s.objects)if(o.resource&&!o.resource->GraphicsRetired()){
        if(complete)o.resource->RetireGraphicsWithShadow();else o.resource->RetireGraphics();
    }
}
void SceneNpcs::ResumeGraphics(const NpcPoseConsumerFactory& factory){
    auto& s=*impl_;Impl::GraphicsTransition transition(s);Require(s.graphics_suspended,"NPC graphics are not retired");
    Require(GraphicsBindingCount()==0,"world-bound NPCs require their actual restored resources");
    std::vector<ActorPoseConsumer> next(s.objects.size());
    for(std::size_t i=0;i<s.objects.size();++i)if(const auto& p=s.objects[i].playback;p&&p->PoseConsumerRequired()){
        Require(bool(factory)&&p->CanRebindPoseConsumer(),"NPC producer cannot resume its original graphics");
        const auto actor=s.states[i].actor;next[i]=factory(actor,s.arena.actors[actor].actor);
        Require(bool(next[i]),"NPC resume factory returned no consumer");
    }
    // Validate every existing producer again after all user-supplied factories.
    // Publish only once all candidates exist; failed preparation is retryable.
    for(std::size_t i=0;i<next.size();++i)if(next[i])Require(s.objects[i].playback->CanRebindPoseConsumer(),"NPC producer changed during resume preparation");
    for(std::size_t i=0;i<next.size();++i)if(next[i])s.objects[i].playback->RebindPoseConsumer(std::move(next[i]));
    s.graphics_suspended=false;
}
void SceneNpcs::ResumeWorldGraphics(const NpcSceneResourceRestoreFactory& factory){
    ResumeWorldGraphicsImpl(factory,{});
}
void SceneNpcs::ResumeWorldGraphicsWithShadows(const NpcSceneCompleteResourceRestoreFactory& factory){ResumeWorldGraphicsImpl({},factory);}
std::unique_ptr<SceneNpcGraphicsResume> SceneNpcs::PrepareWorldGraphicsWithShadows(const NpcSceneCompleteResourceRestoreFactory& factory){return PrepareWorldGraphicsImpl({},factory);}
void SceneNpcs::ResumeWorldGraphicsImpl(const NpcSceneResourceRestoreFactory& factory,const NpcSceneCompleteResourceRestoreFactory& completeFactory){
    auto plan=PrepareWorldGraphicsImpl(factory,completeFactory);plan->CommitValidated();
}
std::unique_ptr<SceneNpcGraphicsResume> SceneNpcs::PrepareWorldGraphicsImpl(const NpcSceneResourceRestoreFactory& factory,const NpcSceneCompleteResourceRestoreFactory& completeFactory){
    auto& s=*impl_;Impl::GraphicsTransition transition(s);
    const bool complete=bool(completeFactory);
    Require(s.graphics_suspended&&(bool(factory)||complete)&&s.complete_graphics_suspended==complete,"NPC world graphics are not retired or restore scope differs");
    for(const auto& o:s.objects)Require(o.resource||!o.playback||!o.playback->PoseConsumerRequired(),"pose-only NPCs require their pose restore factory");
    for(const auto& o:s.objects)if(o.resource){
        Require(o.resource->GraphicsRetired()&&o.graphics_state.has_value(),"NPC resource has no recoverable checkpoint");
        Require(!o.playback||o.playback->CanRebindPoseConsumer(),"NPC producer cannot resume its original resource");
    }
    auto data=std::make_shared<SceneNpcGraphicsResume::Data>();data->next.resize(s.objects.size());data->owner=&s;data->complete=complete;s.pending_resume=data;
    auto& next=data->next;std::set<const void*> identities;std::set<std::uint64_t> handles;
    for(std::size_t i=0;i<s.objects.size();++i)if(const auto& o=s.objects[i];o.resource){
        auto words=std::span(s.objects[i].base.words).first<92>();
        auto resource=complete?completeFactory(i,s.states[i],s.arena.actors[s.states[i].actor].actor,o.resource->Model(),words,SceneObjectGraphicsRuntimeState{*o.graphics_state,o.shadow_state})
                              :factory(i,s.states[i],s.arena.actors[s.states[i].actor].actor,o.resource->Model());
        data->ValidateResource(i,resource);
        if(!complete)resource->AdoptActorResource(words,o.resource->ActorUvAbsenceVerified());
        Require(identities.insert(resource.get()).second,"NPC restore factory shared an actual resource");
        const auto handle=resource->WorldHandle();Require(!handle.value||handles.insert(handle.value).second,"NPC restore factory shared an actual world entry");
        next[i].resource=std::move(resource);
        if(o.playback){next[i].animation=next[i].resource->AnimationConsumer();Require(bool(next[i].animation),"NPC restored resource has no animation consumer");}
    }
    // No original game callbacks run during publication; all candidate native
    // resources and unchanged CPU producers must still match before commit.
    data->Validate();
    auto plan=std::unique_ptr<SceneNpcGraphicsResume>(new SceneNpcGraphicsResume(std::move(data)));
    transition.active=false;return plan;
}
bool SceneNpcs::CanAbandonGraphics()const noexcept{
    const auto& s=*impl_;if(s.operations||s.graphics_transition)return false;
    for(const auto& o:s.objects){
        if(o.playback&&o.playback->PoseConsumerRequired()&&!o.playback->PoseConsumerDetached()&&!o.playback->CanDetachPoseConsumer())return false;
        if(o.resource&&!o.resource->GraphicsRetired()&&!o.resource->CanAbandonGraphics(o.playback&&!o.playback->PoseConsumerDetached()?1:0))return false;
    }
    return true;
}
void SceneNpcs::AbandonGraphics(){
    Require(CanAbandonGraphics(),"NPC resource abandonment requires notified loss and idle producers");
    auto& s=*impl_;Impl::GraphicsTransition transition(s);
    for(auto& o:s.objects){
        if(o.playback&&o.playback->PoseConsumerRequired()&&!o.playback->PoseConsumerDetached())o.playback->DetachPoseConsumer();
        if(o.resource&&!o.resource->GraphicsRetired()){o.resource->AbandonGraphics();o.graphics_state.reset();}
    }
    s.graphics_suspended=true;
}
std::size_t SceneNpcs::GraphicsBindingCount()const noexcept{return std::count_if(impl_->objects.begin(),impl_->objects.end(),[](const auto& o){return bool(o.resource);});}
Matrix SceneNpcs::Model(std::size_t i)const{
    const auto& o=impl_->objects.at(i);if(o.resource)return o.resource->Model();
    const auto& s=impl_->states.at(i);return InstanceMatrix(s.position,s.rotation);
}
bool SceneNpcs::GraphicsSuspended()const noexcept{return impl_->graphics_suspended;}
bool SceneNpcs::UsesPoseConsumer(std::size_t index)const{const auto& p=impl_->objects.at(index).playback;return p&&p->PoseConsumerRequired();}
std::size_t SceneNpcs::PoseConsumerCount()const{return std::count_if(impl_->objects.begin(),impl_->objects.end(),[](const auto& o){return o.playback&&o.playback->PoseConsumerRequired();});}
std::optional<std::size_t> SceneNpcs::FindInteraction(Point3 position,const InteractionEligibility& eligibility) const {
    auto& s=*impl_;for(auto value:position)Require(std::isfinite(value),"invalid NPC interaction position");
    struct Query final:pal4::NpcManagerClosestRuntimeStub {
        Impl& owner;Point3 position;const InteractionEligibility& eligibility;
        Query(Impl& o,Point3 p,const InteractionEligibility& e):owner(o),position(p),eligibility(e){}
        std::uint32_t ReadDword(std::uint32_t address) override {
            if(address>=0x7000 && address<=0x7008 && address%4==0)return std::bit_cast<std::uint32_t>(position[(address-0x7000)/4]);
            if(address>=0x40000000 && address<0x40000000+owner.states.size()*256){
                const auto index=(address-0x40000000)/256,offset=(address-0x40000000)%256;
                if(offset==64)return owner.arena.catalog.npcs[index].flags[1];
                if(offset==68)return owner.arena.catalog.npcs[index].flags[2];
            }
            const auto index=owner.Index(address);const auto offset=address-Impl::Handle(index);
            if(offset==0x654)return 0x40000000+static_cast<std::uint32_t>(index)*256;
            if(offset==0x1f0)return owner.states[index].active;
            if(offset>=0xac && offset<=0xb4 && offset%4==0)return std::bit_cast<std::uint32_t>(owner.states[index].position[(offset-0xac)/4]);
            if(offset==0x14)return 0x10000+static_cast<std::uint32_t>(index);
            throw std::logic_error("unsupported NPC selection read");
        }
        void WriteDword(std::uint32_t address,std::uint32_t value) override{const auto index=owner.Index(address);Require(address-Impl::Handle(index)==0x200 && value<=1,"invalid NPC selection mark");}
        std::uint32_t CountClumpMaterials(std::uint32_t clump) override {
            const auto index=owner.Clump(clump);const auto& actor=owner.arena.actors[owner.states[index].actor].actor;
            Require(actor.render_bindings.has_value(),"NPC selection requires original Atomic mapping");unsigned count{};
            for(std::size_t a=0;a<actor.render_bindings->atomics.size();++a)if(!eligibility || eligibility(index,a))++count;
            return count;
        }
        double ApproximateMagnitude(float x,float y,float z) override {
            static const auto tables=[]{pal4::GameMathTables result;(void)result.CalculateSquareRootTable();return result;}();
            return pal4::GameVectorMath::ApproximateMagnitude({x,y,z},tables);
        }
    } query(s,position,eligibility);
    std::vector<std::uint32_t> candidates;for(auto i:s.name_order)candidates.push_back(Impl::Handle(i));
    const auto selected=pal4::NpcManagerClosestFinder::FindByCoordinateList(candidates,0x7000,false,query);
    return selected?std::optional(s.Index(selected)):std::nullopt;
}
std::optional<Point3> SceneNpcs::EffectPosition(std::string_view name) const {
    const auto handle=impl_->FindNpc(Impl::manager,name);
    if(!handle)return {};
    return impl_->states[impl_->Index(handle)].position;
}
bool SceneNpcs::InteractionEnabled(std::size_t i) const{return impl_->states.at(i).active && impl_->arena.catalog.npcs[i].flags[1]!=0;}
std::string_view SceneNpcs::InteractionScript(std::size_t i) const{return impl_->arena.catalog.npcs.at(i).script;}
float SceneNpcs::InteractionRadius(std::size_t i) const{return std::bit_cast<float>(impl_->arena.catalog.npcs.at(i).flags[2]);}
bool SceneNpcs::HasAction(std::size_t index,std::string_view action) const {
    const auto& actor=impl_->arena.actors[impl_->states.at(index).actor].actor;
    return std::any_of(actor.clips.begin(),actor.clips.end(),[&](const auto& clip){return clip.name==action;});
}
ActorPlayback* SceneNpcs::Playback(std::size_t index){return impl_->objects.at(index).playback.get();}
std::uint32_t SceneNpcs::FindPlacementNpc(std::string_view name) const{return impl_->FindNpc(Impl::manager,name);}
Point3 SceneNpcs::PlacementNpcPosition(std::uint32_t npc) const{return impl_->states.at(impl_->Index(npc)).position;}
void SceneNpcs::SetPlacementNpcPosition(std::uint32_t npc,Point3 position){SetMotionPosition(impl_->Index(npc),position);}
bool SceneNpcs::SetPlacementNpcAction(std::uint32_t npc,std::string_view action){
    Impl::Operation operation(*impl_);auto* playback=Playback(impl_->Index(npc));return playback && playback->Select(action);
}
Point3 SceneNpcs::PlacementNpcRotation(std::uint32_t npc) const{return impl_->states.at(impl_->Index(npc)).rotation;}
float SceneNpcs::PlacementNpcBaselineYaw(std::uint32_t npc) const{
    return impl_->arena.catalog.npcs.at(impl_->Index(npc)).rotation[1];
}
void SceneNpcs::SetPlacementNpcRotation(std::uint32_t npc,Point3 rotation){SetMotionRotation(impl_->Index(npc),rotation);}
bool SceneNpcs::SetPlacementNpcTimedAction(std::uint32_t npc,std::string_view action,float blend){
    Impl::Operation operation(*impl_);auto* playback=Playback(impl_->Index(npc));return playback && playback->SelectBlended(action,blend);
}
void SceneNpcs::CleanupPlacementNpcWeaponEffects(std::uint32_t npc){CleanupWeaponEffects(impl_->Index(npc));}
bool SceneNpcs::SetVisible(std::string_view name,bool visible) {
    Impl::Operation operation(*impl_);
    Require(name.find('\0')==std::string_view::npos,"embedded NUL in NPC name");++impl_->calls;
    if(!impl_->FindNpc(Impl::manager,name))return false;
    const std::string text(name);(void)pal4::ScriptNpcVisibility::SetVisible(text.c_str(),visible,*impl_);++impl_->matched;return true;
}
void SceneNpcs::SetMaterialColor(std::size_t index,std::uint32_t color){
    Impl::Operation operation(*impl_);const auto& resource=impl_->objects.at(index).resource;
    Require(bool(resource),"NPC material requires its actual scene resource");resource->SetMaterialColor(color);
}
void SceneNpcs::LeaveScriptNpc(std::size_t index){
    Impl::Operation operation(*impl_);Require(index<impl_->states.size(),"NPC leave index outside scene");
    (void)impl_->LeaveNpcScript(Impl::world,Impl::Handle(index));
}
void SceneNpcs::CleanupWeaponEffects(std::size_t index){
    const auto& object=impl_->objects.at(index);
    for(auto offset:{0x518u,0x51cu,0x22cu,0x39cu})Require(object.base.Read(offset)==0,"NPC weapon cleanup is not bound");
}
float SceneNpcs::MovementRadius(std::size_t index) const{return std::bit_cast<float>(impl_->objects.at(index).base.Read(0xdc));}
void SceneNpcs::SetMotionPosition(std::size_t index,Point3 p){
    Impl::Operation operation(*impl_);for(float v:p)Require(std::isfinite(v),"invalid NPC motion position");
    auto& state=impl_->states.at(index);if(const auto& resource=impl_->objects[index].resource)resource->SetActorPosition(p);state.position=p;
}
void SceneNpcs::SetMotionRotation(std::size_t index,Point3 p){
    Impl::Operation operation(*impl_);for(float v:p)Require(std::isfinite(v),"invalid NPC motion rotation");
    auto& state=impl_->states.at(index);if(const auto& resource=impl_->objects[index].resource)resource->SetActorRotation(p);state.rotation=p;
}
void SceneNpcs::BindScriptMotion(){Require(!impl_->script_motion_bound,"NPC movement already has an owner");impl_->script_motion_bound=true;}
void SceneNpcs::UnbindScriptMotion() noexcept{impl_->script_motion_bound=false;}
void SceneNpcs::Advance(float seconds){profile::Scope timing("npcs.advance");Impl::Operation operation(*impl_);Require(std::isfinite(seconds) && seconds>=0,"invalid NPC elapsed");for(std::size_t i=0;i<impl_->states.size();++i)if(impl_->states[i].active){auto& object=impl_->objects[i];if(object.resource)(void)object.resource->UpdateActorResources(seconds);if(object.playback)object.playback->Advance(seconds);}++impl_->updates;}
std::span<const SceneNpcState> SceneNpcs::States() const{return impl_->states;}
void SceneNpcs::VisitActive(const std::function<void(std::size_t)>& visit)const{
    Impl::Operation operation(*impl_);Require(bool(visit),"NPC active visitor unavailable");
    for(auto index:impl_->name_order)if(impl_->states[index].active)visit(index);
}
std::span<const std::uint32_t> SceneNpcs::ResourceWords(std::size_t index)const{return std::span(impl_->objects.at(index).base.words).first<92>();}
bool SceneNpcs::HasShadowResources(std::size_t index)const{impl_->RequireRunning();const auto& resource=impl_->objects.at(index).resource;return resource&&resource->HasShadowResources();}
ActorPoseView SceneNpcs::BorrowActorPose(std::size_t index)const{impl_->RequireRunning();const auto& resource=impl_->objects.at(index).resource;Require(bool(resource),"NPC actual pose owner missing");return resource->BorrowActorPose();}
RenderTexture& SceneNpcs::ShadowImage(std::size_t index){impl_->RequireRunning();const auto& resource=impl_->objects.at(index).resource;Require(bool(resource),"NPC shadow image owner missing");return resource->ShadowImage();}
bool SceneNpcs::RenderShadow(std::size_t index,const ShadowGroundSettings& settings,ShadowProjectionStats& stats){Impl::Operation operation(*impl_);const auto& resource=impl_->objects.at(index).resource;Require(bool(resource),"NPC shadow projection owner missing");return resource->RenderActorShadow(settings,stats);}
bool SceneNpcs::Drawable(std::size_t i) const {const auto& s=impl_->states.at(i);return s.active && (s.resource_mode!=0||s.world_attached) && s.geometry_bound && s.material_bound && s.render_bound;}
void SceneNpcs::SampleFrames(std::size_t i,std::vector<Matrix>& frames){Impl::Operation operation(*impl_);auto& object=impl_->objects.at(i);if(object.playback)object.playback->SampleFrames(frames);else SampleActorClipFrames(impl_->arena.actors[impl_->states.at(i).actor].actor,nullptr,0,AnimationTimeMode::loop,frames);}
void SceneNpcs::Sample(std::size_t i,std::vector<Vertex>& output,std::vector<Matrix>* frames){Impl::Operation operation(*impl_);auto& object=impl_->objects.at(i);if(object.playback)object.playback->Sample(output,frames);else SampleActorVertices(impl_->arena.actors[impl_->states.at(i).actor].actor,-1,0,output,AnimationTimeMode::loop,frames);
    object.pose_checksum=0;for(const auto& v:output)object.pose_checksum+=v.position[0]+2.0*v.position[1]+3.0*v.position[2];object.sample_time=object.playback?object.playback->Time():0;++object.samples;
}
void SceneNpcs::WriteReport(std::ostream& output,bool include_source) const {
    output<<std::setprecision(9)<<"{\"calls\":"<<impl_->calls<<",\"matched\":"<<impl_->matched<<",\"updates\":"<<impl_->updates<<",\"native_pose_npcs\":"<<PoseConsumerCount()<<",\"world_resources\":"<<GraphicsBindingCount()<<",\"motion_bound\":"<<(impl_->script_motion_bound?"true":"false")<<",\"npcs\":[";
    for(std::size_t i=0;i<impl_->states.size();++i){if(i)output<<',';const auto& s=impl_->states[i];const auto& o=impl_->objects[i];
        output<<"{\"name\":"<<std::quoted(s.name)<<",\"resource\":"<<std::quoted(s.resource)<<",\"active\":"<<s.active<<",\"resource_mode\":"<<s.resource_mode<<",\"position\":["<<s.position[0]<<','<<s.position[1]<<','<<s.position[2]<<"],\"rotation\":["<<s.rotation[0]<<','<<s.rotation[1]<<','<<s.rotation[2]<<"],\"world\":"<<s.world_attached<<",\"movement\":"<<s.movement_registered<<",\"camera\":"<<s.camera_registered<<",\"collision_bound\":"<<s.collision_bound<<",\"drawable\":"<<Drawable(i)<<",\"enters\":"<<o.enters<<",\"leaves\":"<<o.leaves<<",\"collision_face\":"<<o.collision.words[2]<<",\"animation\":";
        if(o.playback)o.playback->WriteReport(output,include_source);else output<<"null";
        output<<",\"samples\":"<<o.samples<<",\"sample_time\":"<<o.sample_time<<",\"pose_checksum\":"<<std::setprecision(17)<<o.pose_checksum<<std::setprecision(9)<<'}';
    }output<<"]}";Require(bool(output),"cannot write NPC report");
}
}
