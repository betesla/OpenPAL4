#include "vulkan_render_device.h"
#include "vulkan_backend.h"
#include "environment_culling.h"
#include "atomic_submission.h"
#include "librw_vulkan_device.h"
#include "vulkan_scene_renderer.h"
#include "vulkan_effect_renderer.h"
#include "vulkan_render_texture.h"
#include "vulkan_shadow_camera.h"
#include "vulkan_shadow_projection.h"
#include "render/librw/librw_actor_renderer.h"
#include "render/librw/librw_effect_camera_object_host.h"
#include <stdexcept>

namespace pal4::vulkan {
namespace {
class Backend final : public portable::RenderBackend {
public:
    Backend(Host& host,const std::filesystem::path& vertex,const std::filesystem::path& fragment)
        :host_(host),vertex_(vertex),fragment_(fragment),device_(CreateRenderDevice(host)),raster_(std::make_shared<AtomicRaster>(host,*device_,vertex,fragment)),submission_(*raster_,*device_) {
        if(rw::Engine::state!=rw::Engine::Dead)throw std::logic_error("Vulkan backend requires an unused librw engine");
        if(!rw::Engine::init())throw std::runtime_error("librw initialization failed");
        initialized_=true;
        try {
            rw::registerMeshPlugin();rw::registerHAnimPlugin();rw::registerSkinPlugin();rw::registerMatFXPlugin();
            rw::registerUVAnimPlugin();rw::registerUserDataPlugin();
            auto params=MakeLibrwVulkanOpenParams(submission_.Callback());
            if(!rw::Engine::open(&params))throw std::runtime_error("librw Vulkan open failed");opened_=true;
            if(!rw::Engine::start())throw std::runtime_error("librw Vulkan start failed");started_=true;
            world_=rw::World::create();camera_=rw::Camera::create();cameraFrame_=rw::Frame::create();
            if(!world_||!camera_||!cameraFrame_)throw std::runtime_error("librw Vulkan world/camera allocation failed");
            camera_->setFrame(cameraFrame_);world_->addCamera(camera_);cameraAttached_=true;
            SetCameraCallbacks(*device_,[this](const portable::RenderCamera& pose){
                camera_->setProjection(pose.projection==portable::RenderProjection::parallel?rw::Camera::PARALLEL:rw::Camera::PERSPECTIVE);
                rw::Matrix matrix{};matrix.setIdentity();matrix.right={pose.right[0],pose.right[1],pose.right[2]};
                matrix.up={pose.up[0],pose.up[1],pose.up[2]};matrix.at={pose.at[0],pose.at[1],pose.at[2]};
                matrix.pos={pose.eye[0],pose.eye[1],pose.eye[2]};matrix.update();cameraFrame_->transform(&matrix,rw::COMBINEREPLACE);
                camera_->setNearPlane(pose.nearPlane);camera_->setFarPlane(pose.farPlane);
                const rw::V2d window{pose.viewWindow[0],pose.viewWindow[1]};camera_->setViewWindow(&window);
            },[this]{camera_->beginUpdate();},[this]{camera_->endUpdate();});
            SetAmbientCallback(*device_,[this](const std::optional<std::array<float,4>>& color){
                if(!color){if(ambient_){world_->removeLight(ambient_);ambient_->destroy();ambient_=nullptr;}return;}
                if(!ambient_){ambient_=rw::Light::create(rw::Light::AMBIENT);if(!ambient_)throw std::runtime_error("librw ambient allocation failed");world_->addLight(ambient_);}
                ambient_->color={(*color)[0],(*color)[1],(*color)[2],(*color)[3]};
            });
            InstallShadowProjection(host, *device_, vertex, fragment);
        }catch(...){Shutdown();throw;}
    }
    ~Backend() override {Shutdown();}
    portable::RenderDevice& device() override {return *device_;}
    bool needsSkyBackdropBeforeWorld() const noexcept override {return true;}
    bool defersWorldAlphaUntilOpaque() const noexcept override {return true;}
    portable::SceneCulling environmentLayerCulling(std::string_view world,std::string_view scene,
        std::string_view layer) const noexcept override {return EnvironmentLayerCulling(world,scene,layer);}
    rw::Camera* camera() const noexcept {return camera_;}
    std::shared_ptr<void> acquireMatFxShaders() {raster_->PrepareShaders();return raster_;}
    void setReducedDetail(bool enabled){submission_.SetReducedDetail(enabled);}
    void setProfiling(bool enabled){raster_->SetProfiling(enabled);}
    AtomicRasterMetrics metrics()const noexcept{return raster_->Metrics();}
    bool warmupStep(unsigned budget){return raster_->WarmupStep(budget);}
    unsigned fullWarmupStep(unsigned budget){return raster_->WarmupFullStep(budget);}
    bool ownsHost(const Host& host) const noexcept {return &host_==&host;}
    const std::filesystem::path& vertexShader()const noexcept{return vertex_;}
    std::unique_ptr<portable::RenderTexture> createRenderTexture(const portable::RenderTextureOptions& options,std::string& error) override {
        return CreateVulkanRenderTexture(host_,*device_,options,error);
    }
    std::unique_ptr<portable::SceneRenderer> createScene() override {return CreateSurfaceSceneRenderer(submission_,host_);}
    std::unique_ptr<portable::SceneWorldRenderer> createSceneWorld(portable::SceneRenderer& scene,
        std::span<portable::SceneRenderer* const> layers,portable::WorldRenderOrder order) override {
        return CreateVulkanSceneWorldRenderer(scene,layers,order);
    }
    std::unique_ptr<portable::ActorRenderer> createActor() override {return pal4::graphics::CreateLibrwActorRenderer(*world_);}
    void drawEffectClump(portable::ActorRenderer& actor) override {
        // The effect model is a solid shell. Drawing both windings during
        // a fade blends the rear surface through the front one.
        const auto size=ActiveExtent(*device_);
        AtomicSubmission::EffectViewport viewport(submission_,size.width,size.height);
        ScopedAtomicLightmap material(nullptr,{1,1,1,1},-1.f,-1,2);
        actor.Render();
    }
    std::unique_ptr<portable::EffectRenderer> createEffect() override {return CreateVulkanEffectRenderer(host_,*device_,vertex_,fragment_,effectPool_);}
    std::unique_ptr<portable::IEffectCameraObjectRenderFactory> createEffectCameraHosts(std::uint32_t group,std::uint32_t& count) override {
        if(!device_->resourceChangesAllowed() || !camera_ || !rw::engine)
            throw std::logic_error("Vulkan effect camera creation requires the idle live device");
        auto* creatingEngine=rw::engine;
        return std::make_unique<graphics::LibrwEffectCameraObjectHostFactory>(graphics::LibrwEffectCameraObjectCoreBindings{
            *device_,[this]{return camera_;},[creatingEngine]{return rw::engine==creatingEngine &&
                rw::Engine::state==rw::Engine::Started && rw::platform==rw::PLATFORM_VULKAN;},
            0u,group,count,nullptr,[this]{
                if(!camera_ || !camera_->getFrame())throw std::logic_error("Vulkan effect camera target is unavailable");
                const auto* matrix=camera_->getFrame()->getLTM();
                if(!matrix)throw std::logic_error("Vulkan effect camera frame is unavailable");
                portable::RenderCamera pose;
                pose.eye={matrix->pos.x,matrix->pos.y,matrix->pos.z};
                pose.right={matrix->right.x,matrix->right.y,matrix->right.z};
                pose.up={matrix->up.x,matrix->up.y,matrix->up.z};
                pose.at={matrix->at.x,matrix->at.y,matrix->at.z};
                pose.nearPlane=camera_->nearPlane;pose.farPlane=camera_->farPlane;
                pose.viewWindow={camera_->viewWindow.x,camera_->viewWindow.y};
                pose.projection=camera_->projection==rw::Camera::PARALLEL?portable::RenderProjection::parallel:portable::RenderProjection::perspective;
                std::string error;if(!device_->setCamera(pose,error))throw std::runtime_error("Vulkan effect camera synchronization: "+error);
            }});
    }
    std::unique_ptr<portable::ShadowCamera> createShadowCamera() override {return CreateVulkanShadowCamera(*device_);}
private:
    void Shutdown() noexcept {
        if(ambient_){world_->removeLight(ambient_);ambient_->destroy();ambient_=nullptr;}
        if(cameraAttached_){world_->removeCamera(camera_);cameraAttached_=false;}
        if(rw::engine && rw::engine->currentCamera==camera_)rw::engine->currentCamera=nullptr;
        if(camera_){camera_->setFrame(nullptr);camera_->destroy();camera_=nullptr;}
        if(cameraFrame_){cameraFrame_->destroy();cameraFrame_=nullptr;}
        if(world_){world_->destroy();world_=nullptr;}
        if(started_){rw::Engine::stop();started_=false;}
        if(opened_){rw::Engine::close();opened_=false;}
        if(initialized_){rw::Engine::term();initialized_=false;}
    }
    Host& host_;std::filesystem::path vertex_,fragment_;
    std::unique_ptr<portable::RenderDevice> device_;
    std::shared_ptr<AtomicRaster> raster_;
    std::shared_ptr<EffectRasterPool> effectPool_=CreateEffectRasterPool();
    AtomicSubmission submission_;
    rw::World* world_{};rw::Camera* camera_{};rw::Frame* cameraFrame_{};
    rw::Light* ambient_{};
    bool initialized_{},opened_{},started_{},cameraAttached_{};
};
}
std::shared_ptr<void> AcquireVulkanMatFxShaders(portable::RenderBackend& backend) {
    auto* actual=dynamic_cast<Backend*>(&backend);if(!actual)throw std::invalid_argument("foreign Vulkan backend");
    return actual->acquireMatFxShaders();
}
void SetVulkanReducedDetail(portable::RenderBackend& backend,bool enabled){
    auto* actual=dynamic_cast<Backend*>(&backend);
    if(!actual)throw std::invalid_argument("foreign Vulkan backend");
    actual->setReducedDetail(enabled);
}
void SetVulkanAtomicProfiling(portable::RenderBackend& backend,bool enabled){
    auto* actual=dynamic_cast<Backend*>(&backend);if(!actual)throw std::invalid_argument("foreign Vulkan backend");actual->setProfiling(enabled);
}
AtomicRasterMetrics VulkanAtomicMetrics(portable::RenderBackend& backend){
    auto* actual=dynamic_cast<Backend*>(&backend);if(!actual)throw std::invalid_argument("foreign Vulkan backend");return actual->metrics();
}
bool VulkanBackendWarmupStep(portable::RenderBackend& backend,unsigned budget){
    auto* actual=dynamic_cast<Backend*>(&backend);if(!actual)throw std::invalid_argument("foreign Vulkan backend");return actual->warmupStep(budget);
}
unsigned VulkanBackendFullWarmupStep(portable::RenderBackend& backend,unsigned budget){
    auto* actual=dynamic_cast<Backend*>(&backend);if(!actual)throw std::invalid_argument("foreign Vulkan backend");return actual->fullWarmupStep(budget);
}
bool VulkanBackendOwnsHost(portable::RenderBackend& backend,const Host& host) {
    auto* actual=dynamic_cast<Backend*>(&backend);return actual && actual->ownsHost(host);
}
std::filesystem::path VulkanBackendVertexShader(portable::RenderBackend& backend) {
    auto* actual=dynamic_cast<Backend*>(&backend);if(!actual)throw std::invalid_argument("foreign Vulkan backend");return actual->vertexShader();
}
rw::Camera* VulkanBackendCamera(portable::RenderBackend& backend) {
    auto* actual=dynamic_cast<Backend*>(&backend);
    if(!actual)throw std::invalid_argument("foreign Vulkan backend");
    return actual->camera();
}
std::unique_ptr<portable::RenderBackend> CreateVulkanBackend(Host& host,const std::filesystem::path& vertex,
                                                             const std::filesystem::path& fragment) {
    return std::make_unique<Backend>(host,vertex,fragment);
}
}
