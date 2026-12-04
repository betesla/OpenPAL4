#include "core/characters/actor_shadow_mask.h"
#include "core/base/frame_profile.h"
#include "core/effects/render_backend.h"
#include "core/effects/shadow_atomic_flags.h"
#include <stdexcept>
namespace pal4::portable {
namespace {void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}}
struct ActorShadowMask::Impl final:ShadowMaskStages {
    RenderBackend& backend;
    RenderDevice& device;
    Actor actor;
    std::shared_ptr<ShadowHookNames> names;
    std::unique_ptr<ActorShadowFlags> flags;
    ShadowMaskSequenceOptions options;
    std::shared_ptr<ActorRenderer> gpu;
    std::unique_ptr<ShadowLight> light;
    std::unique_ptr<ShadowCamera> camera;
    std::unique_ptr<RenderTexture> primary,stereo,effects;
    bool initialized{},busy{},failed{},hasImage{},prepared{},resourceRoot{};
    Impl(RenderBackend& owner,const Actor& source,std::shared_ptr<ShadowHookNames> hooks,ShadowMaskSequenceOptions sequence,ShadowCameraAllocation allocation)
        :backend(owner),device(owner.device()),actor(source),names(std::move(hooks)),options(sequence){
        Require(bool(names) && actor.borrowed_skin_bind_frames && actor.render_bindings,"shadow mask requires original shadow resource and hook names");
        Require(allocation==ShadowCameraAllocation::immediate||allocation==ShadowCameraAllocation::deferred,"invalid shadow camera allocation policy");
        gpu=backend.createActor();gpu->Build(actor);light=gpu->CreateShadowLight();
        if(allocation==ShadowCameraAllocation::immediate)Activate();
    }
    void Activate(){
        Require(!busy&&!failed&&!camera&&device.resourceChangesAllowed(),"invalid shadow camera activation");
        auto nextCamera=backend.createShadowCamera();
        std::string error;auto nextPrimary=backend.createRenderTexture({64,64},error);if(!nextPrimary)throw std::runtime_error(error);
        const int size=options.downsample?32:64;
        std::unique_ptr<RenderTexture> nextStereo;
        if(options.downsample){nextStereo=backend.createRenderTexture({size,size},error);if(!nextStereo)throw std::runtime_error(error);}
        auto nextEffects=backend.createRenderTexture({size,size},error);if(!nextEffects)throw std::runtime_error(error);
        camera=std::move(nextCamera);primary=std::move(nextPrimary);stereo=std::move(nextStereo);effects=std::move(nextEffects);
    }
    void Deactivate(){
        Require(!busy&&device.resourceChangesAllowed(),"shadow camera retirement during active work");
        effects.reset();stereo.reset();primary.reset();camera.reset();initialized=false;hasImage=false;
    }
    void PrepareGeometry(bool after)override{
        profile::Scope timing("shadow.geometry_flags");
        if(!flags)flags=std::make_unique<ActorShadowFlags>(actor,*names);
        flags->Update(after);gpu->SetGeometryFlags(actor.render_bindings->geometry_flags);prepared=!after;
    }
    void RenderMask(const RenderCamera& pose)override{
        profile::Scope timing("shadow.mask_submit");
        std::string error;if(!device.renderShadowMask(*primary,*gpu,pose,error))throw std::runtime_error(error);
    }
    void Downsample()override{
        profile::Scope timing("shadow.downsample");
        Require(bool(stereo),"shadow sequence has no downsample surface");camera->Downsample(*stereo,*primary);
    }
    void Filter(std::uint32_t iterations)override{
        profile::Scope timing("shadow.filter");
        camera->Filter(stereo?*stereo:*primary,*effects,iterations);
    }
    void RenderPose(std::span<const Matrix> pose,const Matrix* root,const std::array<float,4>& local,const std::array<float,4>& world){
        Require(!busy&&!failed&&camera&&(resourceRoot?!root:bool(root)),"invalid shadow pose/root ownership");busy=true;hasImage=false;
        struct Guard{bool& busy;~Guard(){busy=false;}} guard{busy};
        try{
            { profile::Scope stage("shadow.pose_copy"); gpu->SetFrames(pose);if(root)gpu->SetInstanceMatrix(*root); }
            const auto input=light->CameraInput(local,world);
            if(!initialized){camera->Initialize(input);initialized=true;}
            { profile::Scope stage("shadow.sequence"); (void)camera->RenderSequence(input,options,*this); }
            hasImage=true;
        }catch(const std::exception& error){
            failed=true;
            if(prepared)try{PrepareGeometry(true);}catch(const std::exception& cleanup){throw std::runtime_error(std::string(error.what())+"; shadow geometry cleanup: "+cleanup.what());}
            throw;
        }catch(...){failed=true;throw;}
    }
};
ActorShadowMask::ActorShadowMask(RenderBackend& backend,const Actor& actor,std::shared_ptr<ShadowHookNames> names,ShadowMaskSequenceOptions options,ShadowCameraAllocation allocation)
    :impl_(std::make_shared<Impl>(backend,actor,std::move(names),options,allocation)){}
ActorShadowMask::~ActorShadowMask()=default;
void ActorShadowMask::Render(std::span<const Matrix> pose,const Matrix& root,const std::array<float,4>& local,const std::array<float,4>& world){
    impl_->RenderPose(pose,&root,local,world);
}
ActorSecondaryRootServices ActorShadowMask::RootServices(){
    auto owner=impl_;Require(!owner->busy&&!owner->failed&&!owner->resourceRoot,"shadow root already borrowed or unavailable");
    auto services=MakeActorSecondaryRootServices(owner->gpu);owner->resourceRoot=true;
    return {[owner,set=std::move(services.set_transform)](const ActorMatrixState& matrix){Require(!owner->busy&&!owner->failed,"shadow root mutation during mask work");set(matrix);},
        [owner,update=std::move(services.update_objects)]{Require(!owner->busy&&!owner->failed,"shadow root update during mask work");update();}};
}
ActorFrameState ActorShadowMask::BorrowRootFrameState()const{return impl_->gpu->BorrowRootFrameState();}
void ActorShadowMask::RenderResourcePose(std::span<const Matrix> pose,const std::array<float,4>& local,const std::array<float,4>& world){impl_->RenderPose(pose,nullptr,local,world);}
RenderTexture& ActorShadowMask::Image(){auto& s=*impl_;Require(s.hasImage && !s.failed && !s.busy,"shadow image is not available");return s.stereo?*s.stereo:*s.primary;}
ShadowProjectionStats ActorShadowMask::ProjectGround(const ShadowGroundSettings& settings,const ShadowProjectionQuery& query,const std::array<float,4>* currentTarget){
    auto& s=*impl_;auto& mask=Image();s.busy=true;
    struct Guard{bool& busy;~Guard(){busy=false;}} guard{s.busy};
    try{return s.camera->ProjectGround(mask,settings,query,currentTarget);}
    catch(...){s.failed=true;s.hasImage=false;throw;}
}
bool ActorShadowMask::Failed()const{return impl_->failed;}
void ActorShadowMask::ActivateCamera(){impl_->Activate();}
void ActorShadowMask::DeactivateCamera(){impl_->Deactivate();}
bool ActorShadowMask::CameraActive()const{return bool(impl_->camera);}
ActorShadowMaskRuntimeState ActorShadowMask::CaptureRuntimeState()const{
    const auto& s=*impl_;Require(!s.busy&&!s.failed&&!s.prepared&&s.device.resourceChangesAllowed(),"shadow mask checkpoint requires idle healthy owner");
    ActorShadowMaskRuntimeState out;out.options=s.options;out.resource=s.gpu->CaptureShadowRuntimeState(*s.light);
    out.initialized=s.initialized;out.has_image=s.hasImage;
    if(s.camera)out.camera=s.camera->CaptureRuntimeState();
    if(s.hasImage)out.image=(s.stereo?s.stereo:s.primary)->CapturePixels();
    return out;
}
ShadowFrameResources ActorShadowMask::BorrowFrameResources()const{
    const auto& s=*impl_;Require(!s.busy&&!s.failed&&!s.prepared&&s.device.resourceChangesAllowed(),"shadow Frame borrow requires idle healthy owner");
    return {s.gpu.get(),s.light.get(),s.camera.get()};
}
void ActorShadowMask::RestoreRuntimeState(const ActorShadowMaskRuntimeState& saved){
    auto& s=*impl_;Require(!s.busy&&!s.failed&&!s.prepared&&!s.resourceRoot&&impl_.use_count()==1&&s.device.resourceChangesAllowed(),"shadow mask restoration requires retired consumers and idle healthy owner");
    Require(saved.version==1&&saved.options==s.options,"shadow mask checkpoint options/version differ");
    Require(saved.initialized==saved.has_image&&saved.has_image==saved.image.has_value()&&(!saved.initialized||saved.camera.has_value()),"shadow mask checkpoint image/lifecycle differs");
    Require(!saved.camera||saved.camera->initialized==saved.initialized,"shadow mask checkpoint camera initialization differs");
    auto next=std::make_shared<Impl>(s.backend,s.actor,s.names,s.options,saved.camera?ShadowCameraAllocation::immediate:ShadowCameraAllocation::deferred);
    next->light.reset();next->light=next->gpu->RestoreShadowRuntimeState(next->actor,saved.resource);
    next->actor.render_bindings->geometry_flags=saved.resource.actor.geometry_flags;
    if(saved.camera)next->camera->RestoreRuntimeState(*saved.camera);
    if(saved.image)(next->stereo?next->stereo:next->primary)->RestorePixels(*saved.image);
    next->initialized=saved.initialized;next->hasImage=saved.has_image;
    impl_.swap(next);
}
}
