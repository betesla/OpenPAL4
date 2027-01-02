#include "core/combat/combat_actor_resource.h"
#include "core/characters/actor_resource_storage.h"
#include "core/scene/arena_source.h"
#include "core/effects/render_backend.h"
#include "core/resources/game_resource_frame_view.h"
#include <bit>
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Need(bool value,const char* message){if(!value)throw std::logic_error(message);}
struct NoUv final:IRwDictSchemaUpdateRuntime {
    std::uint32_t ReadWord(std::uint32_t)override{throw std::logic_error("Combat actor UV schema unavailable");}
    std::uint32_t ListBegin(std::uint32_t)override{throw std::logic_error("Combat actor UV list unavailable");}
    std::uint32_t ListEnd(std::uint32_t)override{throw std::logic_error("Combat actor UV list unavailable");}
    void AdvanceUVAnim(std::uint32_t,float)override{throw std::logic_error("Combat actor UV animation unavailable");}
    void ApplyUVAnim(std::uint32_t)override{throw std::logic_error("Combat actor UV animation unavailable");}
};
}
struct CombatActorResource::Impl final:GameResourceManagerRuntimeStub {
    const Actor& source_actor;std::shared_ptr<ActorRenderer> actor;ActorResourceStorage storage{};
    ActorSecondaryRootServices secondary;std::unique_ptr<ActorShadowBinding> shadow;
    std::unique_ptr<ActorResourcePose> pose;RenderDevice* device{};
    const std::function<void()>* draw{};bool bound{},busy{};
    struct Guard {bool& flag;explicit Guard(bool& f):flag(f){Need(!f,"Combat actor resource reentered");flag=true;}~Guard(){flag=false;}};
    Impl(const Actor& source,std::shared_ptr<ActorRenderer> a,ActorRootConsumer root,std::uint32_t identity):source_actor(source),actor(std::move(a)){
        Need(actor && root && identity,"Combat actor resource requires actual main/root identity");
        GameResourceFrameView(storage).Construct();storage[5]=identity;storage[6]=1u;
        ActorSecondaryRootServices forwarding{
            [this](const ActorMatrixState& m){Need(bool(secondary.set_transform),"Combat secondary root unavailable");secondary.set_transform(m);},
            [this]{Need(bool(secondary.update_objects),"Combat secondary root unavailable");secondary.update_objects();}};
        pose=std::make_unique<ActorResourcePose>(storage,actor,std::move(root),std::move(forwarding));pose->Initialize();
    }
    ~Impl(){try{Unbind();}catch(...){std::terminate();}}
    bool FrustumTestSphere(std::uint32_t camera,std::uint32_t* source)override{
        Need(device && camera==1u && source==storage.data()+56,"foreign Combat component camera or sphere");
        std::array<float,4> sphere;for(unsigned i=0;i<4;++i)sphere[i]=std::bit_cast<float>(source[i]);
        SphereVisibility visibility;std::string error;
        if(!device->classifySphere(sphere,visibility,error))throw std::runtime_error(error);
        return visibility!=SphereVisibility::outside;
    }
    void RenderClumpRaw(std::uint32_t clump)override{Need(draw && clump==storage[5],"foreign Combat body clump");(*draw)();}
    void RenderCameraRaw(std::uint32_t*,std::uint32_t)override{throw std::logic_error("Combat shadow camera requires its actual binding");}
    void Unbind(){
        if(!bound)return;
        Guard guard(busy);
        if(shadow){shadow->Close();secondary={};shadow.reset();}
        bound=false;
    }
};
CombatActorResource::CombatActorResource(const Actor& source,std::shared_ptr<ActorRenderer> actor,ActorRootConsumer root,std::uint32_t identity)
    :impl_(std::make_unique<Impl>(source,std::move(actor),std::move(root),identity)){}
CombatActorResource::~CombatActorResource()=default;
void CombatActorResource::BindWorld(RenderBackend& backend,ArenaSource& source,std::string_view model,
    std::shared_ptr<SceneWorldRenderer> world,ActorShadowIdentities identities,bool load_shadow){
    auto& p=*impl_;Impl::Guard guard(p.busy);
    Need(!p.bound && world && backend.device().resourceChangesAllowed() && !model.empty(),"Combat actor world binding requires an idle actual world");
    const std::string directory="gamedata\\PALActor\\"+std::string(model)+"\\";
    const auto& actor=p.source_actor;
    const auto uva=source.ReadObjectMember(directory,std::string(model)+".uva");
    Need(actor.render_bindings && actor.render_bindings->material_uv_animations,"Combat actor UV metadata unavailable");
    bool slots{};for(const auto& material:*actor.render_bindings->material_uv_animations)for(const auto& name:material)slots|=!name.empty();
    Need(!uva&&!slots,"Combat actor UV schema owner is not bound");
    if(load_shadow)if(auto shadow=source.ReadOriginalShadowActorResource(directory,model,actor)){
        auto candidate=std::make_unique<ActorShadowBinding>(backend,std::span<std::uint32_t>(p.storage),*shadow,
            source.ReadOriginalShadowHookNames(),identities,std::move(world),MakeActorShadowPoseSource(p.actor));
        auto secondary=candidate->RootServices();secondary.set_transform(p.actor->ResourceRootTransform());secondary.update_objects();
        p.secondary=std::move(secondary);p.shadow=std::move(candidate);
    }
    p.bound=true;
}
void CombatActorResource::SetPosition(std::array<float,3> value){auto& p=*impl_;Impl::Guard guard(p.busy);p.pose->Position(value);}
void CombatActorResource::SetRotation(std::array<float,3> value){auto& p=*impl_;Impl::Guard guard(p.busy);p.pose->Rotation(value);}
void CombatActorResource::SetScale(std::array<float,3> value){auto& p=*impl_;Impl::Guard guard(p.busy);p.pose->Scale(value);}
void CombatActorResource::ResetTransform(){auto& p=*impl_;Impl::Guard guard(p.busy);p.pose->ResetTransform();}
void CombatActorResource::EnableShadow(bool enabled){auto& p=*impl_;Impl::Guard guard(p.busy);Need(p.bound,"Combat actor world is not bound");if(p.shadow)(void)p.shadow->Enable(enabled?1u:0u);}
void CombatActorResource::Update(float elapsed){
    auto& p=*impl_;Impl::Guard guard(p.busy);Need(p.bound && std::isfinite(elapsed) && elapsed>=0,"Combat actor update requires a live world and elapsed time");
    NoUv schema;if(p.shadow){(void)p.shadow->Update(elapsed,schema);return;}
    struct Runtime final:IGameResourceFrameRuntime {void RenderCameraScene(std::uint32_t*,float,std::uint32_t*)override{throw std::logic_error("unexpected Combat shadow update");}} runtime;
    (void)GameResourceFrameView(p.storage).UpdateAndRenderClump(elapsed,runtime,schema);
}
bool CombatActorResource::RenderBody(RenderDevice& device,const std::function<void()>& draw){
    auto& p=*impl_;Impl::Guard guard(p.busy);Need(p.bound && bool(draw),"Combat body requires live resource and draw");
    p.device=&device;p.draw=&draw;struct Reset{Impl& p;~Reset(){p.device=nullptr;p.draw=nullptr;}} reset{p};
    return GameResourceFrameView(p.storage).RenderClump(1u,p);
}
bool CombatActorResource::RenderComponents(RenderDevice& device,const ShadowGroundSettings& settings,ShadowProjectionStats& stats){
    auto& p=*impl_;Impl::Guard guard(p.busy);Need(p.bound,"Combat component requires live world");
    stats={};
    if(p.shadow)return p.shadow->Render(settings,stats);
    p.device=&device;struct Reset{Impl& p;~Reset(){p.device=nullptr;}} reset{p};
    return GameResourceFrameView(p.storage).RenderClump2(1u,p);
}
bool CombatActorResource::HasShadow()const noexcept{return bool(impl_->shadow);}
void CombatActorResource::UnbindWorld(){impl_->Unbind();}
}
