#include "core/characters/monster_scene_lifecycle.h"
#include "core/characters/active_character_fade.h"
#include "core/characters/monster_scene_collision.h"
#include "core/characters/monster_scene_graphics.h"
#include "core/characters/monster_scene_runtime.h"
#include "core/scene/camera_render_object.h"
#include "core/scene/game_arena_script_character_callbacks.h"
#include "core/objects/base_object_hand_effect.h"
#include "core/objects/base_object_attached_effect.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <exception>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
namespace {
using CameraWords=std::array<std::uint32_t,sizeof(CameraRenderState)/sizeof(std::uint32_t)>;
CameraRenderState CameraImage(const MonsterBehaviorManagerState& state){
    CameraWords words{};std::copy_n(state.words.begin()+0x38/4,words.size(),words.begin());
    return std::bit_cast<CameraRenderState>(words);
}
void RequireNoOwnedCamera(const CameraRenderState& image){
    if(image.camera || image.auxiliary_camera || image.primary_raster || image.stereo_raster ||
       image.effects_raster || image.first_pipeline || image.second_pipeline || image.texture)
        throw std::logic_error("monster camera resource cleanup is not bound");
}
void RequireNoOwnedEffects(const MonsterBehaviorManagerState& state){
    for(const auto offset:{0x518u,0x51cu,0x22cu,0x39cu})
        if(state.words[offset/4])throw std::logic_error("monster weapon cleanup is not bound");
    for(const auto offset:{0x4f8u,0x500u,0x508u,0x510u,0x520u,0x528u,0x53cu})
        if(state.words[offset/4+1])throw std::logic_error("monster effect cleanup is not bound");
}
class UnboundCameraCleanup final:public ICameraRenderCleanupRuntime {
    [[noreturn]] static void Missing(){throw std::logic_error("monster camera resource cleanup is not bound");}
public:
    void DetachTextureRaster(std::uint32_t) override{Missing();}
    void DestroyTexture(std::uint32_t) override{Missing();}
    void DestroyPipeline(std::uint32_t) override{Missing();}
    std::uint32_t GetCameraWorld(std::uint32_t) override{Missing();}
    void RemoveFromWorld(std::uint32_t,std::uint32_t) override{Missing();}
    void DestroyCamera(std::uint32_t) override{Missing();}
    std::uint32_t DestroyRaster(std::uint32_t) override{Missing();}
};
void CleanupCamera(MonsterBehaviorManagerState& state){
    auto image=CameraImage(state);RequireNoOwnedCamera(image);UnboundCameraCleanup runtime;
    (void)CameraRenderObject::Cleanup(image,runtime);
    const auto words=std::bit_cast<CameraWords>(image);
    std::copy(words.begin(),words.end(),state.words.begin()+0x38/4);
}
bool CollisionBindingActive(const MonsterBehaviorManagerState& state){
    constexpr std::size_t offset=0x564/4;
    return state.words[offset+24]==0x444320 && state.words[offset+25]==0x444330 &&
           state.words[offset+26]==0x7e1840 && state.words[offset+27]==0x444390;
}
bool CollisionBindingHasCallbacks(const MonsterBehaviorManagerState& state){
    constexpr std::size_t offset=0x564/4;
    return state.words[offset+24] || state.words[offset+25] || state.words[offset+26] ||
           state.words[offset+27] || (state.words[offset+10]&0xffu);
}
}
struct MonsterSceneLifecycle::Impl {
    MonsterSceneRuntime& scene;MonsterSceneGraphics& graphics;
    ActiveCharacterFade fade;
    std::vector<std::unique_ptr<MonsterSceneCollision>> collision;
    Impl(MonsterSceneRuntime& s,MonsterSceneGraphics& g,SceneCollision& c):scene(s),graphics(g) {
        if(!s.ActorsBound())throw std::logic_error("monster lifecycle requires actors");
        collision.resize(s.Monsters().Size());
        for(std::size_t i=0;i<s.ActorCount();++i){
            auto& actor=s.Actor(i);const auto h=actor.Handle();
            if(!graphics.Registered(h) || collision.at(h.index))throw std::logic_error("monster lifecycle identity mismatch");
            auto registration=std::make_unique<MonsterSceneCollision>(s.Resources().Source(),s.Monsters(),h,c,graphics.Distance(h),actor.ManagerToken());
            registration->Register();collision[h.index]=std::move(registration);
        }
    }
    MonsterSceneActor& Actor(SceneMonsterHandle h){
        (void)scene.Monsters().Source(h);
        for(std::size_t i=0;i<scene.ActorCount();++i)if(scene.Actor(i).Handle()==h)return scene.Actor(i);
        throw std::invalid_argument("monster lifecycle actor missing");
    }
};
MonsterSceneLifecycle::MonsterSceneLifecycle(MonsterSceneRuntime& s,MonsterSceneGraphics& g,SceneCollision& c)
    :impl_(std::make_unique<Impl>(s,g,c)){s.BindLifecycle(*this);}
MonsterSceneLifecycle::~MonsterSceneLifecycle(){
    auto& s=*impl_;s.scene.UnbindLifecycle(*this);
    for(std::size_t i=0;i<s.collision.size();++i)if(s.collision[i]){
        const auto h=s.scene.Monsters().Handle(i);
        if(s.collision[i]->Registered())s.collision[i]->Unregister();
        if(s.graphics.Registered(h))s.graphics.Unregister(h);
        s.graphics.Distance(h).ResetClump();
    }
}
bool MonsterSceneLifecycle::Enqueue(SceneMonsterHandle h){
    auto& s=*impl_;auto& actor=s.Actor(h);auto& state=actor.State();
    if(!s.collision.at(h.index)->Registered() || !s.graphics.Registered(h) || !state.words[0x1f0/4])return false;
    RequireNoOwnedCamera(CameraImage(state));RequireNoOwnedEffects(state);
    const auto accepted=s.fade.Enqueue(actor.Label(),s.graphics.Distance(h),[&s,h]{
        auto& actor=s.Actor(h);auto& state=actor.State();RequireNoOwnedEffects(state);
        CleanupCamera(state);actor.Motion().ClearCollisionBinding();
        s.collision.at(h.index)->Unregister();s.graphics.Unregister(h);
        s.graphics.Distance(h).ResetClump();
    });
    if(accepted)state.words[0x1f0/4]=0;
    return accepted;
}
void MonsterSceneLifecycle::UnregisterMovement(SceneMonsterHandle h){
    auto& s=*impl_;(void)s.Actor(h);
    if(s.collision.at(h.index)->Registered())s.collision[h.index]->Unregister();
}
std::uint32_t MonsterSceneLifecycle::EnterScript(SceneMonsterHandle h){
    auto& s=*impl_;auto& actor=s.Actor(h);
    (void)actor.RestartAnimationFlag(); // Reject frame/behavior reentry before mutating shared registrations.
    struct Runtime final:IGameArenaScriptCharacterRuntime {
        Impl& owner;MonsterSceneActor& actor;SceneMonsterHandle handle;
        bool registered_collision{},graphics_from_world{},graphics_from_atomics{},distance_restored{},initialized_motion{};
        bool restart_change_attempted{};std::uint32_t previous_restart{};
        bool distance_was_registered{};
        static constexpr std::uint32_t World(){return 0x2000;}
        static constexpr std::uint32_t Adapter(){return 0x3000;}
        static constexpr std::uint32_t CollisionTree(){return 0x5000;}
        Runtime(Impl& s,MonsterSceneActor& a,SceneMonsterHandle h)
            :owner(s),actor(a),handle(h),distance_was_registered(s.graphics.Registered(h)){}
        std::uint32_t ReadWord(std::uint32_t address)override{
            const auto token=actor.ManagerToken();
            if(address==World()+48)return 1; // The committed scene owner is validated by Actor().
            if(address==World()+16)return 0x6000; // Real camera is supplied by the scene render pass.
            if(address==World()+404)return CollisionTree(); // The actor retains its bound floor surface.
            if(address==Adapter())return Adapter();
            if(address==token+12||address==token+20||address==token+24||address==token+0x1f0)
                return actor.State().words[(address-token)/4];
            std::ostringstream message;
            message<<"monster script enter read outside owned fields at 0x"<<std::hex<<address;
            throw std::logic_error(message.str());
        }
        void RequireClump(std::initializer_list<std::uint32_t> values)const{
            if(values.size()!=1||*values.begin()!=actor.State().words[5])
                throw std::logic_error("foreign monster script enter clump");
        }
        void RequireRenderResources(){
            if(!owner.graphics.Uploaded())
                throw std::logic_error("monster script entry has no uploaded renderer");
            const auto renderers=owner.graphics.Renderers();
            if(handle.index>=renderers.size()||!renderers[handle.index])
                throw std::logic_error("monster script entry has no retained renderer");
            (void)owner.graphics.Distance(handle);
        }
        void RegisterGraphics(bool world_attachment){
            RequireRenderResources();
            const bool already_registered=owner.graphics.Registered(handle);
            owner.graphics.Register(handle);
            if(!already_registered){
                if(world_attachment)graphics_from_world=true;
                else graphics_from_atomics=true;
            }
        }
        void Rollback(){
            std::exception_ptr failure;
            const auto attempt=[&](auto&& action){try{action();}catch(...){if(!failure)failure=std::current_exception();}};
            if(graphics_from_atomics)attempt([&]{owner.graphics.Unregister(handle);});
            if(distance_restored)attempt([&]{owner.graphics.Distance(handle).ResetClump();});
            if(restart_change_attempted)attempt([&]{actor.SetRestartAnimationFlag(previous_restart);});
            if(initialized_motion)attempt([&]{actor.Motion().ClearCollisionBinding();});
            if(registered_collision)attempt([&]{owner.collision.at(handle.index)->Unregister();});
            if(graphics_from_world)attempt([&]{owner.graphics.Unregister(handle);});
            graphics_from_atomics=graphics_from_world=distance_restored=registered_collision=initialized_motion=restart_change_attempted=false;
            if(failure)std::rethrow_exception(failure);
        }
        std::uint32_t Call(GameArenaScriptCharacterCall op,std::initializer_list<std::uint32_t> args)override{
            using Op=GameArenaScriptCharacterCall;
            const auto token=actor.ManagerToken(),clump=actor.State().words[5];
            const auto values=std::span(args.begin(),args.size());
            switch(op){
            case Op::AddClump:
                if(values.size()!=2||values[0]!=World()||values[1]!=clump)throw std::logic_error("foreign monster world clump");
                RegisterGraphics(true);return clump;
            case Op::GetMovementAdapter:
                if(!values.empty())throw std::logic_error("invalid monster movement adapter request");
                return Adapter();
            case Op::SetClumpProperties:
                if(values.size()!=6||values[0]!=Adapter()||values[1]!=clump||values[2]!=1||
                   values[3]!=0||values[4]!=0||values[5]!=0)
                    throw std::logic_error("unsupported monster movement properties");
                if(owner.collision.at(handle.index)->Registered())owner.collision.at(handle.index)->Sync();
                else{owner.collision.at(handle.index)->Register();registered_collision=true;}
                return clump;
            case Op::SetAnimationFlag:
                if(values.size()!=2||values[0]!=token+0x170||values[1]!=1)
                    throw std::logic_error("invalid monster script restart callback");
                previous_restart=actor.RestartAnimationFlag();restart_change_attempted=true;
                actor.SetRestartAnimationFlag(1);return 1;
            case Op::RenderCamera:
                if(values.size()!=3||values[0]!=token||values[1]!=1||values[2]!=0x6000)
                    throw std::logic_error("invalid monster render callback");
                if(actor.State().words[12]||actor.State().words[13])
                    throw std::logic_error("monster shadow camera resource is not bound");
                RequireNoOwnedCamera(CameraImage(actor.State()));RequireRenderResources();return 0;
            case Op::Virtual72:
                if(values.size()!=3||values[0]!=token||values[1]!=actor.State().words[3]||values[2]!=0xffffffffu)
                    throw std::logic_error("invalid monster attached-effect callback");
                if(actor.State().words[0x530/4])
                    throw std::logic_error("monster attached effect entry is not bound");
                return 0;
            case Op::ProcessClumpAtomics:
                if(values.size()!=2||values[0]!=clump||values[1]!=World()+300)
                    throw std::logic_error("invalid monster clump geometry callback");
                // ActorRenderer retains and consumes this geometry in the normal draw pass.
                RequireRenderResources();return clump;
            case Op::ProcessAtomics:
                RequireClump(args);RequireRenderResources();
                if(!distance_was_registered)distance_restored=true;
                owner.graphics.Distance(handle).RegisterClump();return clump;
            case Op::ProcessAtomicsFinal:
                RequireClump(args);RegisterGraphics(false);return clump;
            case Op::GetCharacterProperty:
                if(!values.empty())throw std::logic_error("invalid monster collision property query");
                if(actor.Motion().Failed())throw std::logic_error("monster floor collision owner is failed");
                return 1;
            case Op::InitializeProperties:{
                if(values.size()!=2||values[0]!=token||values[1]!=CollisionTree())
                    throw std::logic_error("invalid monster collision property binding");
                const bool active=CollisionBindingActive(actor.State());
                if(!active&&CollisionBindingHasCallbacks(actor.State()))
                    throw std::logic_error("monster collision callback image is partially initialized");
                if(!active){initialized_motion=true;actor.Motion().InitializeCollisionBinding();
                    if(!CollisionBindingActive(actor.State()))throw std::logic_error("monster collision binding was not published");}
                return 1;
            }
            default:throw std::logic_error("monster script enter requires an unbound scene resource owner");
            }
        }
    } runtime(s,actor,h);
    try{return GameArenaScriptCharacterCallbacks::Enter(Runtime::World(),actor.ManagerToken(),runtime);}
    catch(...){const auto original=std::current_exception();runtime.Rollback();std::rethrow_exception(original);}
}
std::uint32_t MonsterSceneLifecycle::LeaveScript(SceneMonsterHandle h){
    auto& s=*impl_;auto& actor=s.Actor(h);
    struct Runtime final:IGameArenaScriptCharacterRuntime {
        Impl& owner;MonsterSceneActor& actor;SceneMonsterHandle handle;
        static constexpr std::uint32_t World(){return 0x2000;}
        static constexpr std::uint32_t Adapter(){return 0x3000;}
        Runtime(Impl& s,MonsterSceneActor& a,SceneMonsterHandle h):owner(s),actor(a),handle(h){}
        std::uint32_t ReadWord(std::uint32_t address)override{
            if(address==World()+48)return 1; // Borrowed committed arena, validated by Actor().
            if(address==Adapter())return Adapter();
            const auto token=actor.ManagerToken();
            if(address==token+20||address==token+24)return actor.State().words[(address-token)/4];
            throw std::logic_error("monster script leave read outside owned fields");
        }
        std::uint32_t Call(GameArenaScriptCharacterCall op,std::initializer_list<std::uint32_t> args)override{
            using Op=GameArenaScriptCharacterCall;const auto token=actor.ManagerToken(),clump=actor.State().words[5];
            const auto values=std::span(args.begin(),args.size());
            const auto one=[&](auto identity){if(values.size()!=1||values[0]!=identity)throw std::logic_error("foreign monster leave callback");};
            switch(op){
            case Op::CleanupCamera:one(token);CleanupCamera(actor.State());return token;
            case Op::GetObjectProperty:one(token);actor.Motion().ClearCollisionBinding();return token;
            case Op::SetStateFlag:
                if(values.size()!=2||values[0]!=token||values[1])throw std::logic_error("foreign monster leave activity");
                actor.State().words[0x1f0/4]=0;return 0;
            case Op::CleanupObject:{
                one(token);RequireNoOwnedEffects(actor.State());BaseObjectState base;
                std::copy_n(actor.State().words.begin(),base.words.size(),base.words.begin());
                IBaseObjectNamedWeaponRuntime runtime;const auto result=BaseObjectHandEffect::CleanupAll(base,runtime);
                std::copy(base.words.begin(),base.words.end(),actor.State().words.begin());return result;}
            case Op::Virtual76:{
                one(token);const auto effect=actor.State().words[0x53c/4];
                if(effect&&effect!=0xffffffffu)throw std::logic_error("monster attached effect leave is not bound");
                BaseObjectState base;std::copy_n(actor.State().words.begin(),base.words.size(),base.words.begin());
                IBaseObjectAttachedEffectRuntime runtime;const auto result=BaseObjectAttachedEffect::UpdateRotated(base,runtime);
                std::copy(base.words.begin(),base.words.end(),actor.State().words.begin());return result;}
            case Op::GetMovementAdapter:if(!values.empty())throw std::logic_error("invalid monster movement adapter callback");return Adapter();
            case Op::SetClumpRenderCallback:
                if(values.size()!=2||values[0]!=Adapter()||values[1]!=clump)throw std::logic_error("foreign monster movement leave");
                owner.collision.at(handle.index)->Unregister();return clump;
            case Op::RemoveClump:
                if(values.size()!=2||values[0]!=World()||values[1]!=clump)throw std::logic_error("foreign monster world clump");
                owner.graphics.Unregister(handle);return clump;
            case Op::ResetAtomicCallbacks:one(clump);owner.graphics.Unregister(handle);return clump;
            case Op::ResetMaterialCallbacks:one(clump);owner.graphics.Distance(handle).ResetClump();return clump;
            case Op::ProcessClumpAtomicsWrapper:one(clump);owner.graphics.Unregister(handle);return clump;
            default:throw std::logic_error("monster script leave requires an unbound scene resource owner");
            }
        }
    } runtime(s,actor,h);
    return GameArenaScriptCharacterCallbacks::Leave(Runtime::World(),actor.ManagerToken(),runtime);
}
std::uint32_t MonsterSceneLifecycle::LeaveScript(std::string_view name){
    if(auto* actor=impl_->scene.FindActor(name))return LeaveScript(actor->Handle());
    return 0;
}
void MonsterSceneLifecycle::Advance(float seconds){
    if(!std::isfinite(seconds) || seconds<0)throw std::invalid_argument("invalid monster lifecycle time");
    for(auto& registration:impl_->collision)
        if(registration && registration->Registered())registration->Sync();
    impl_->fade.Advance(seconds);
}
bool MonsterSceneLifecycle::Registered(SceneMonsterHandle h) const{
    (void)impl_->scene.Monsters().Source(h);
    return impl_->collision.at(h.index)->Registered() && impl_->graphics.Registered(h);
}
std::size_t MonsterSceneLifecycle::Pending() const noexcept{return impl_->fade.Size();}
}
