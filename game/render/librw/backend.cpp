#include "render/librw/librw_render_backend.h"
#include "backend_factory.h"
#include "render/librw/librw_effect_camera_object_host.h"
#include "shadow_camera.h"
#include "frame_runtime_state.h"
#include "pal4_pipeline.h"
#include "core/characters/actor_shadow_mask.h"
#include "render/librw/librw_actor_renderer.h"
#include "render/librw/librw_scene_renderer.h"
#include "render/librw/librw_device.h"
#include "render/librw/librw_effect_renderer.h"
#include "core/effects/scene_render_queue.h"
#include <stdexcept>

namespace pal4::graphics {
namespace {
void RequireContext(const LibrwDevice& device,bool drawing=false){
    if(!device.contextCurrent() || (drawing && !device.frameActive()))
        throw std::logic_error(drawing?"librw draw requires an active frame on its current context":"librw resource requires its current context");
}
class LeasedSceneWorld final:public portable::SceneWorldRenderer {
    std::shared_ptr<LibrwDevice> device_;
    std::unique_ptr<portable::SceneWorldRenderer> world_;
public:
    LeasedSceneWorld(std::shared_ptr<LibrwDevice> device,std::unique_ptr<portable::SceneWorldRenderer> world)
        :device_(std::move(device)),world_(std::move(world)){}
    void Render(std::span<const portable::DrawAppearance> appearance,const portable::SceneRenderOptions& options,
                std::span<const portable::SceneWorldLayer> layers,std::span<const portable::SceneWorldActor> actors)override{
        RequireContext(*device_,true);
        for(const auto& layer:layers)if(layer.options.alpha_queue)layer.options.alpha_queue->KeepAlive(device_);
        for(const auto& actor:actors)if(actor.options.alpha_queue)actor.options.alpha_queue->KeepAlive(device_);
        world_->Render(appearance,options,layers,actors);
    }
    void Synchronize()override{RequireContext(*device_);world_->Synchronize();}
    void QueryShadowGround(const portable::ShadowProjectionBox& box,const portable::ShadowProjectionVisitor& visit)const override{
        RequireContext(*device_,true);world_->QueryShadowGround(box,visit);
    }
    std::vector<portable::SceneWorldActorHandle> AttachActors(std::span<portable::ActorRenderer* const>)override;
    void DetachActors(std::span<const portable::SceneWorldActorHandle> handles)override{RequireContext(*device_);world_->DetachActors(handles);}
    bool GraphicsAbandoned()const noexcept override{return device_->contextAbandoned();}
    void AbandonActors(std::span<const portable::SceneWorldActorHandle> handles)override{
        if(!device_->contextAbandoned())throw std::logic_error("world abandoned retirement requires notified context loss");
        world_->DetachActors(handles);
    }
    std::vector<portable::SceneWorldAssociation> Associations()const override{return world_->Associations();}
    portable::SceneWorldActorHandle ActorHandle(const portable::ActorRenderer&)const override;
    portable::SceneWorldRuntimeState CaptureRuntimeState(std::span<const portable::SceneWorldActorHandle> actors)const override{
        RequireContext(*device_);if(device_->frameActive())throw std::logic_error("world checkpoint requires an idle frame");
        return world_->CaptureRuntimeState(actors);
    }
    std::vector<portable::SceneWorldActorHandle> RestoreRuntimeState(const portable::SceneWorldRuntimeState&,std::span<portable::ActorRenderer* const>)override;
};
class LeasedScene final : public portable::SceneRenderer {
    // Declaration order matters: destroy GPU resources before releasing device.
    std::shared_ptr<LibrwDevice> device_;
    std::unique_ptr<portable::SceneRenderer> scene_;
public:
    LeasedScene(std::shared_ptr<LibrwDevice> device, std::shared_ptr<Pal4Pipeline> pipeline):device_(std::move(device)),
        scene_(CreateLibrwSceneRenderer(*device_->world(), std::move(pipeline))){}
    void Build(const portable::Scene& scene) override {RequireContext(*device_);scene_->Build(scene);}
    void Render(std::span<const portable::DrawAppearance> appearance,
                const portable::SceneRenderOptions& options) override {RequireContext(*device_,true);
        if(options.alpha_queue)options.alpha_queue->KeepAlive(device_);
        scene_->Render(appearance,options);}
    const portable::SceneRenderStats& stats() const override {return scene_->stats();}
    std::shared_ptr<const portable::ClumpDistanceSource> DistanceSource() const override {return scene_->DistanceSource();}
    bool Owns(const std::shared_ptr<LibrwDevice>& device)const{return device_==device;}
    LibrwSceneRenderer* ForDevice(const std::shared_ptr<LibrwDevice>& device)const{
        return device==device_?static_cast<LibrwSceneRenderer*>(scene_.get()):nullptr;
    }
    std::unique_ptr<portable::SceneWorldRenderer> CreateWorld(std::span<portable::SceneRenderer* const> layers,portable::WorldRenderOrder order){
        RequireContext(*device_);std::vector<LibrwSceneRenderer*> native;
        for(auto* renderer:layers){auto* leased=dynamic_cast<LeasedScene*>(renderer);
            if(!leased||leased->device_!=device_)throw std::logic_error("librw world: foreign device/backend resource");
            native.push_back(static_cast<LibrwSceneRenderer*>(leased->scene_.get()));}
        return std::make_unique<LeasedSceneWorld>(device_,static_cast<LibrwSceneRenderer*>(scene_.get())->CreateWorld(native,order));
    }
};
class LeasedActor final : public portable::ActorRenderer {
    std::shared_ptr<LibrwDevice> device_;
    std::unique_ptr<portable::ActorRenderer> actor_;
public:
    explicit LeasedActor(std::shared_ptr<LibrwDevice> device):device_(std::move(device)),
        actor_(CreateLibrwActorRenderer(*device_->world())){}
    void Build(const portable::Actor& actor) override {RequireContext(*device_);actor_->Build(actor);}
    std::optional<portable::Matrix> SceneHandHookMatrix(bool left)const override {RequireContext(*device_);return actor_->SceneHandHookMatrix(left);}
    std::optional<portable::Matrix> NamedHookWorldMatrix(std::string_view name)const override {RequireContext(*device_);return actor_->NamedHookWorldMatrix(name);}
    void SetMaterialColor(std::uint32_t color) override {RequireContext(*device_);actor_->SetMaterialColor(color);}
    void SetFaceTexture(const portable::Texture& texture,std::string_view name) override {RequireContext(*device_);actor_->SetFaceTexture(texture,name);}
    void RestoreFaceTexture() override {RequireContext(*device_);actor_->RestoreFaceTexture();}
    void SetLegTexture(const portable::Texture& texture,std::string_view name) override {RequireContext(*device_);actor_->SetLegTexture(texture,name);}
    void RestoreLegTexture() override {RequireContext(*device_);actor_->RestoreLegTexture();}
    void RefreshAlphaBindings() override {RequireContext(*device_);actor_->RefreshAlphaBindings();}
    portable::ActorPoseView BorrowCurrentPose()const override {RequireContext(*device_);return actor_->BorrowCurrentPose();}
    std::unique_ptr<portable::ActorSceneHandAttachment> AttachSceneHand(portable::ActorRenderer& child,pal4::BaseObjectState& state,std::array<float,3> scale,std::string_view effect,bool left,portable::SceneHandServices& services)override{
        RequireContext(*device_);if(!device_->resourceChangesAllowed())throw std::logic_error("scene hand attachment requires an idle device");
        auto* leased=dynamic_cast<LeasedActor*>(&child);auto* native=leased?leased->ForDevice(device_):nullptr;
        if(!native)throw std::logic_error("scene hand renderer belongs to another device");
        struct Binding final:portable::ActorSceneHandAttachment {
            std::shared_ptr<LibrwDevice> device;std::unique_ptr<portable::ActorSceneHandAttachment> inner;
            Binding(std::shared_ptr<LibrwDevice> d,std::unique_ptr<portable::ActorSceneHandAttachment> i):device(std::move(d)),inner(std::move(i)){}
            ~Binding()override{try{Close();}catch(...){std::terminate();}}
            void Synchronize()override{RequireContext(*device);if(!inner)throw std::logic_error("scene hand binding is closed");inner->Synchronize();}
            void Close()override{if(!inner)return;RequireContext(*device);if(!device->resourceChangesAllowed())throw std::logic_error("scene hand detach requires an idle device");inner->Close();inner.reset();}
        };
        return std::make_unique<Binding>(device_,actor_->AttachSceneHand(*native,state,scale,effect,left,services));
    }
    std::unique_ptr<portable::ActorHandAttachment> AttachCombatHand(portable::ActorRenderer& child,std::string_view hook,std::uint32_t animationId)override{
        RequireContext(*device_);if(!device_->resourceChangesAllowed())throw std::logic_error("Combat hand attachment requires an idle device");
        auto* leased=dynamic_cast<LeasedActor*>(&child);auto* native=leased?leased->ForDevice(device_):nullptr;
        if(!native)throw std::logic_error("Combat hand renderer belongs to another device");
        struct Binding final:portable::ActorHandAttachment {
            std::shared_ptr<LibrwDevice> device;std::unique_ptr<portable::ActorHandAttachment> inner;
            Binding(std::shared_ptr<LibrwDevice> d,std::unique_ptr<portable::ActorHandAttachment> i):device(std::move(d)),inner(std::move(i)){}
            ~Binding()override{try{Close();}catch(...){std::terminate();}}
            void Synchronize()override{RequireContext(*device);if(!inner)throw std::logic_error("Combat hand binding is closed");inner->Synchronize();}
            void Close()override{if(!inner)return;RequireContext(*device);if(!device->resourceChangesAllowed())throw std::logic_error("Combat hand detach requires an idle device");inner->Close();inner.reset();}
        };
        auto inner=actor_->AttachCombatHand(*native,hook,animationId);
        return std::make_unique<Binding>(device_,std::move(inner));
    }
    portable::ActorResourceBounds CalculateResourceBounds()const override {
        RequireContext(*device_);if(device_->frameActive())throw std::logic_error("resource bounds require an idle frame");
        return actor_->CalculateResourceBounds();
    }
    portable::ActorLocalBox CalculateResourceBox(std::uint32_t mode)const override {
        RequireContext(*device_);if(device_->frameActive())throw std::logic_error("resource bounds require an idle frame");
        return actor_->CalculateResourceBox(mode);
    }
    std::array<float,4> CalculateResourceSphere(std::uint32_t mode)const override {
        RequireContext(*device_);if(device_->frameActive())throw std::logic_error("resource bounds require an idle frame");
        return actor_->CalculateResourceSphere(mode);
    }
    portable::ActorMatrixState ResourceRootTransform()const override {
        RequireContext(*device_);if(device_->frameActive())throw std::logic_error("resource root query requires an idle frame");
        return actor_->ResourceRootTransform();
    }
    portable::ActorFrameState BorrowRootFrameState()const override {
        RequireContext(*device_);if(device_->frameActive())throw std::logic_error("source root observation requires an idle frame");
        return actor_->BorrowRootFrameState();
    }
    portable::ActorLocalBox ResourceBoxFromPoints(std::span<const std::array<float,3>> points)const override {
        RequireContext(*device_);return actor_->ResourceBoxFromPoints(points);
    }
    std::size_t WorldBindingCount()const override{RequireContext(*device_);return actor_->WorldBindingCount();}
    void SetFrustumCallbacks(bool enabled)override{RequireContext(*device_);actor_->SetFrustumCallbacks(enabled);}
    bool FrustumCollisionAllowed()const override{RequireContext(*device_);return actor_->FrustumCollisionAllowed();}
    portable::rw_math::RotationQueryResult QueryRootRotation()const override{RequireContext(*device_);return actor_->QueryRootRotation();}
    std::optional<portable::ClumpCollisionHit> IntersectLine(std::array<float,3> start,std::array<float,3> end)const override{RequireContext(*device_);return actor_->IntersectLine(start,end);}
    std::vector<std::vector<portable::CollisionTriangle>> CollisionTriangles()const override{RequireContext(*device_);return actor_->CollisionTriangles();}
    portable::ActorRuntimeState CaptureRuntimeState()const override {
        RequireContext(*device_);
        if(device_->frameActive())throw std::logic_error("librw checkpoint requires an idle frame");
        return actor_->CaptureRuntimeState();
    }
    portable::ShadowActorRuntimeState CaptureShadowRuntimeState(const portable::ShadowLight&)const override;
    std::unique_ptr<portable::ShadowLight> RestoreShadowRuntimeState(const portable::Actor&,const portable::ShadowActorRuntimeState&)override;
    void RestoreRuntimeState(const portable::Actor& actor,const portable::ActorRuntimeState& state)override {
        RequireContext(*device_);
        if(device_->frameActive())throw std::logic_error("librw restoration requires an idle frame");
        actor_->RestoreRuntimeState(actor,state);
    }
    void SetFrames(std::span<const portable::Matrix> frames) override {RequireContext(*device_);actor_->SetFrames(frames);}
    std::vector<portable::Matrix> SetOriginalPose(const portable::AnimationClip* clip,float seconds)override{
        RequireContext(*device_);return actor_->SetOriginalPose(clip,seconds);
    }
    std::vector<portable::Matrix> SetOriginalBlendPose(const portable::AnimationClip& from,const portable::AnimationClip& to,float weight)override{
        RequireContext(*device_);return actor_->SetOriginalBlendPose(from,to,weight);
    }
    portable::ActorPoseConsumer OriginalAnimationConsumer()override{
        RequireContext(*device_);auto consume=actor_->OriginalAnimationConsumer();
        return [device=device_,consume=std::move(consume)](const portable::ActorPoseEvent& event){
            RequireContext(*device);return consume(event);
        };
    }
    portable::ActorRootConsumer OriginalRootConsumer()override{
        RequireContext(*device_);auto consume=actor_->OriginalRootConsumer();
        return [device=device_,consume=std::move(consume)](const portable::ActorRootEvent& event){
            RequireContext(*device);return consume(event);
        };
    }
    void SetGeometryFlags(std::span<const std::uint32_t> flags) override {RequireContext(*device_);actor_->SetGeometryFlags(flags);}
    void SetInstanceMatrix(const portable::Matrix& matrix) override {RequireContext(*device_);actor_->SetInstanceMatrix(matrix);}
    std::unique_ptr<portable::ShadowLight> CreateShadowLight() override;
    void Render(std::span<const portable::DrawAppearance> appearance,const portable::ActorRenderOptions& options) override {
        RequireContext(*device_,true);
        if(options.alpha_queue)options.alpha_queue->KeepAlive(device_);
        actor_->Render(appearance,options);
    }
    const portable::ActorRenderStats& stats() const override {return actor_->stats();}
    LibrwActorRenderer* ForDevice(const std::shared_ptr<LibrwDevice>& device)const{
        return device==device_?static_cast<LibrwActorRenderer*>(actor_.get()):nullptr;
    }
};
std::vector<portable::SceneWorldActorHandle> LeasedSceneWorld::AttachActors(std::span<portable::ActorRenderer* const> actors){
    RequireContext(*device_);std::vector<portable::ActorRenderer*> native;
    for(auto* actor:actors){auto* leased=dynamic_cast<LeasedActor*>(actor);auto* resource=leased?leased->ForDevice(device_):nullptr;
        if(!resource)throw std::logic_error("librw world: actor belongs to a foreign device/backend");
        native.push_back(resource);}
    return world_->AttachActors(native);
}
portable::SceneWorldActorHandle LeasedSceneWorld::ActorHandle(const portable::ActorRenderer& actor)const{
    RequireContext(*device_);const auto* leased=dynamic_cast<const LeasedActor*>(&actor);
    const auto* resource=leased?leased->ForDevice(device_):nullptr;
    return resource?world_->ActorHandle(*resource):portable::SceneWorldActorHandle{};
}
std::vector<portable::SceneWorldActorHandle> LeasedSceneWorld::RestoreRuntimeState(const portable::SceneWorldRuntimeState& state,std::span<portable::ActorRenderer* const> actors){
    RequireContext(*device_);if(device_->frameActive())throw std::logic_error("world restoration requires an idle frame");
    std::vector<portable::ActorRenderer*> native;
    for(auto* actor:actors){auto* leased=dynamic_cast<LeasedActor*>(actor);auto* resource=leased?leased->ForDevice(device_):nullptr;
        if(!resource)throw std::logic_error("world restoration: foreign actor device/backend");
        native.push_back(resource);}
    return world_->RestoreRuntimeState(state,native);
}
class LeasedShadowLight final:public portable::ShadowLight {
    std::shared_ptr<LibrwDevice> device_;
    std::unique_ptr<portable::ShadowLight> light_;
public:
    LeasedShadowLight(std::shared_ptr<LibrwDevice> device,std::unique_ptr<portable::ShadowLight> light)
        :device_(std::move(device)),light_(std::move(light)){}
    const portable::ShadowLight* ForDevice(const std::shared_ptr<LibrwDevice>& device)const{return device==device_?light_.get():nullptr;}
    void Bind(std::unique_ptr<portable::ShadowLight> light)noexcept{light_=std::move(light);}
    portable::ShadowLightRuntimeState CaptureRuntimeState()const override{
        RequireContext(*device_);if(!device_->resourceChangesAllowed())throw std::logic_error("shadow light checkpoint requires idle device");
        return light_->CaptureRuntimeState();
    }
    void RestoreRuntimeState(const portable::ShadowLightRuntimeState& state)override{
        RequireContext(*device_);if(!device_->resourceChangesAllowed())throw std::logic_error("shadow light restoration requires idle device");
        light_->RestoreRuntimeState(state);
    }
    portable::ShadowCameraInput CameraInput(const std::array<float,4>& dimensions,const std::array<float,4>& target)override{
        RequireContext(*device_);return light_->CameraInput(dimensions,target);
    }
};
portable::ShadowActorRuntimeState LeasedActor::CaptureShadowRuntimeState(const portable::ShadowLight& light)const{
    RequireContext(*device_);if(!device_->resourceChangesAllowed())throw std::logic_error("shadow actor checkpoint requires idle device");
    const auto* owner=dynamic_cast<const LeasedShadowLight*>(&light);const auto* native=owner?owner->ForDevice(device_):nullptr;
    if(!native)throw std::logic_error("shadow actor checkpoint: foreign light device");
    return actor_->CaptureShadowRuntimeState(*native);
}
std::unique_ptr<portable::ShadowLight> LeasedActor::RestoreShadowRuntimeState(const portable::Actor& source,const portable::ShadowActorRuntimeState& state){
    RequireContext(*device_);if(!device_->resourceChangesAllowed())throw std::logic_error("shadow actor restoration requires idle device");
    // Allocate the lease before publication; wrapping the returned resource
    // cannot fail after the lower actor has committed its candidate.
    auto light=std::make_unique<LeasedShadowLight>(device_,nullptr);
    light->Bind(actor_->RestoreShadowRuntimeState(source,state));return light;
}
std::unique_ptr<portable::ShadowLight> LeasedActor::CreateShadowLight(){
    RequireContext(*device_);return std::make_unique<LeasedShadowLight>(device_,actor_->CreateShadowLight());
}
class LeasedEffect final:public portable::EffectRenderer {
    std::shared_ptr<LibrwDevice> device_;
    std::unique_ptr<portable::EffectRenderer> effect_;
public:
    explicit LeasedEffect(std::shared_ptr<LibrwDevice> device):device_(std::move(device)),effect_(CreateLibrwEffectRenderer()){}
    void Build(std::span<const portable::Texture> textures) override {RequireContext(*device_);effect_->Build(textures);}
    std::uint32_t Render(std::span<const portable::Vertex> vertices,std::span<const portable::Draw> draws,
                         const std::array<float,16>& model,const portable::EffectRenderState& state,
                         std::span<const portable::DrawAppearance> appearance) override {
        RequireContext(*device_,true);return effect_->Render(vertices,draws,model,state,appearance);
    }
};
class Backend final : public portable::RenderBackend {
    std::shared_ptr<LibrwDevice> device_;
    struct PipelineOwner {
        std::shared_ptr<LibrwDevice> device;
        Pal4Pipeline pipeline;
        explicit PipelineOwner(std::shared_ptr<LibrwDevice> d) : device(std::move(d)) {}
    };
    std::weak_ptr<PipelineOwner> pipeline_;
    std::vector<LibrwSceneRenderer*> Scenes(std::span<portable::SceneRenderer* const> input)const{
        std::vector<LibrwSceneRenderer*> out;
        for(auto* scene:input){auto* owner=dynamic_cast<LeasedScene*>(scene);auto* native=owner?owner->ForDevice(device_):nullptr;
            if(!native)throw std::logic_error("global Frame checkpoint: foreign scene device/backend");
            out.push_back(native);}
        return out;
    }
    std::vector<LibrwActorRenderer*> Actors(std::span<portable::ActorRenderer* const> input)const{
        std::vector<LibrwActorRenderer*> out;
        for(auto* actor:input){auto* owner=dynamic_cast<LeasedActor*>(actor);auto* native=owner?owner->ForDevice(device_):nullptr;
            if(!native)throw std::logic_error("global Frame checkpoint: foreign actor device/backend");
            out.push_back(native);}
        return out;
    }
    std::vector<ShadowFrameOwner> Shadows(std::span<const portable::ActorShadowMask* const> input)const{
        std::vector<ShadowFrameOwner> out;
        for(auto* mask:input){
            if(!mask)throw std::logic_error("global Frame checkpoint: null shadow mask");
            const auto resources=mask->BorrowFrameResources();
            const auto* actor=dynamic_cast<const LeasedActor*>(resources.actor);
            const auto* light=dynamic_cast<const LeasedShadowLight*>(resources.light);
            ShadowFrameOwner owner;owner.actor=actor?actor->ForDevice(device_):nullptr;owner.light=light?light->ForDevice(device_):nullptr;
            if(!owner.actor||!owner.light)throw std::logic_error("global Frame checkpoint: foreign shadow actor/light device");
            if(resources.camera)owner.cameras=LibrwShadowCameraFrames(*resources.camera,device_);
            out.push_back(owner);
        }
        return out;
    }
public:
    explicit Backend(std::shared_ptr<LibrwDevice> device):device_(std::move(device)){}
    std::shared_ptr<Pal4Pipeline> AcquirePipeline() {
        RequireContext(*device_);
        auto owner = pipeline_.lock();
        if (!owner) { owner = std::make_shared<PipelineOwner>(device_); pipeline_ = owner; }
        return std::shared_ptr<Pal4Pipeline>(owner, &owner->pipeline);
    }
    portable::RenderDevice& device() override {return *device_;}
    std::unique_ptr<portable::RenderTexture> createRenderTexture(const portable::RenderTextureOptions& options,std::string& error) override {return device_->createRenderTexture(options,error);}
    void abandonContext() noexcept {device_->abandonContext();}
    bool useFramebuffer(std::uint32_t framebuffer,int width,int height,std::string& error) {
        return device_->useFramebuffer(framebuffer,width,height,error);
    }
    std::unique_ptr<portable::SceneRenderer> createScene() override {RequireContext(*device_);return std::make_unique<LeasedScene>(device_, AcquirePipeline());}
    std::unique_ptr<portable::SceneWorldRenderer> createSceneWorld(portable::SceneRenderer& world,
        std::span<portable::SceneRenderer* const> layers,portable::WorldRenderOrder order)override{
        RequireContext(*device_);auto* scene=dynamic_cast<LeasedScene*>(&world);
        if(!scene||!scene->Owns(device_))throw std::logic_error("librw world: BSP belongs to a foreign device/backend");
        // CreateWorld also rejects a different device for every bound layer.
        return scene->CreateWorld(layers,order);
    }
    std::unique_ptr<portable::ActorRenderer> createActor() override {RequireContext(*device_);return std::make_unique<LeasedActor>(device_);}
    std::unique_ptr<portable::EffectRenderer> createEffect() override {RequireContext(*device_);return std::make_unique<LeasedEffect>(device_);}
    std::unique_ptr<portable::IEffectCameraObjectRenderFactory> createEffectCameraHosts(std::uint32_t group,std::uint32_t& count) override {
        RequireContext(*device_);return std::make_unique<LibrwEffectCameraObjectHostFactory>(LibrwEffectCameraObjectBindings{*device_,0u,group,count,nullptr});
    }
    std::unique_ptr<portable::ShadowCamera> createShadowCamera() override {RequireContext(*device_);return CreateLibrwShadowCamera(device_);}
    portable::RenderFrameRuntimeState CaptureFrameRuntimeState(std::span<portable::SceneRenderer* const> scenes,std::span<portable::ActorRenderer* const> actors)const override{
        RequireContext(*device_);const auto s=Scenes(scenes);const auto a=Actors(actors);
        return graphics::CaptureFrameRuntimeState(*device_,s,a);
    }
    void RestoreFrameRuntimeState(const portable::RenderFrameRuntimeState& state,std::span<portable::SceneRenderer* const> scenes,std::span<portable::ActorRenderer* const> actors)override{
        RequireContext(*device_);const auto s=Scenes(scenes);const auto a=Actors(actors);
        graphics::RestoreFrameRuntimeState(*device_,state,s,a);
    }
    portable::RenderFrameRuntimeState CaptureFrameRuntimeStateWithShadows(std::span<portable::SceneRenderer* const> scenes,std::span<portable::ActorRenderer* const> actors,std::span<const portable::ActorShadowMask* const> masks)const override{
        RequireContext(*device_);const auto s=Scenes(scenes);const auto a=Actors(actors);const auto shadow=Shadows(masks);
        return graphics::CaptureFrameRuntimeState(*device_,s,a,shadow);
    }
    void RestoreFrameRuntimeStateWithShadows(const portable::RenderFrameRuntimeState& state,std::span<portable::SceneRenderer* const> scenes,std::span<portable::ActorRenderer* const> actors,std::span<const portable::ActorShadowMask* const> masks)override{
        RequireContext(*device_);const auto s=Scenes(scenes);const auto a=Actors(actors);const auto shadow=Shadows(masks);
        graphics::RestoreFrameRuntimeState(*device_,state,s,a,shadow);
    }
};
}
std::unique_ptr<portable::RenderBackend> MakeLibrwBackend(std::shared_ptr<LibrwDevice> device,std::string& error,LibrwBackendOptions options){
    if(!device->setSampleCenters(options.d3d9_sample_centers?SampleCenters::d3d9:SampleCenters::opengl,error))return {};
    if(options.original_alpha_test){
        rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAGREATER);
        rw::SetRenderState(rw::ALPHATESTREF,0);
    }
    return std::make_unique<Backend>(std::move(device));
}
std::shared_ptr<void> AcquireLibrwMatFxPipeline(portable::RenderBackend& backend) {
    auto* native = dynamic_cast<Backend*>(&backend);
    if (!native) throw std::invalid_argument("MatFX requires a librw backend");
    return native->AcquirePipeline();
}
bool SetLibrwFramebuffer(portable::RenderBackend& backend,std::uint32_t framebuffer,int width,int height,std::string& error){
    auto* native=dynamic_cast<Backend*>(&backend);
    if(!native){error="framebuffer composition requires a librw backend";return false;}
    return native->useFramebuffer(framebuffer,width,height,error);
}
bool AbandonLibrwContext(portable::RenderBackend& backend) noexcept {
    auto* native=dynamic_cast<Backend*>(&backend);
    if(!native)return false;
    native->abandonContext();return true;
}
}
