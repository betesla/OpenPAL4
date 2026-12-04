#include "core/characters/actor_shadow_binding.h"
#include "core/base/frame_profile.h"
#include "core/effects/render_backend.h"
#include "core/resources/game_resource_frame_view.h"
#include <bit>
#include <cmath>
#include <stdexcept>
#include <algorithm>
namespace pal4::portable {
namespace {void Need(bool value,const char* message){if(!value)throw std::logic_error(message);}}
ActorShadowPoseSource MakeActorShadowPoseSource(std::shared_ptr<ActorRenderer> main){
    Need(bool(main),"shadow pose source requires the actual main resource");
    const auto identity=main;ActorShadowPoseSource source([main=std::move(main)]{return main->BorrowCurrentPose();});
    source.actor_=identity;return source;
}
struct ActorShadowBinding::Impl final:GameResourceManagerRuntimeStub {
    RenderDevice& device;GameResourceFrameView resource;
    ActorShadowIdentities ids;std::uint32_t main;
    std::shared_ptr<SceneWorldRenderer> world;ActorShadowPoseSource pose;
    ActorShadowMask mask;bool busy{},failed{},closed{},resourceRoot{},rootPending{},published{};
    const ShadowGroundSettings* settings{};ShadowProjectionStats stats{};
    static constexpr std::uint32_t cameraRole=1;
    static const Actor& ValidateSource(GameResourceFrameView state,ActorShadowIdentities ids,
        const std::shared_ptr<SceneWorldRenderer>& world,const ActorShadowPoseSource& pose,const Actor& source){
        const auto main=state.words[5];
        Need(main&&ids.shadow&&ids.light&&ids.world&&ids.shadow!=ids.light&&ids.shadow!=main&&ids.light!=main&&world&&pose,"shadow binding requires real resources, identities and pose source");
        Need(!state.words[11]&&!state.words[12]&&!state.words[13],"shadow resource slots already borrowed");
        return source;
    }
    Impl(RenderBackend& backend,GameResourceFrameView state,const Actor& shadow,
        std::shared_ptr<ShadowHookNames> names,ActorShadowIdentities identities,
        std::shared_ptr<SceneWorldRenderer> scene,ActorShadowPoseSource source,ShadowMaskSequenceOptions sequence,bool publish=true)
        :device(backend.device()),resource(state),ids(identities),main(state.words[5]),world(std::move(scene)),pose(std::move(source)),
         mask(backend,ValidateSource(state,identities,world,pose,shadow),std::move(names),sequence,ShadowCameraAllocation::deferred){
        // Publish only after real Clump/light construction succeeds. Embedded
        // SDK camera-pointer words are not populated with invented allocations.
        if(publish)Publish(0);
    }
    void Publish(std::uint32_t enabled)noexcept{resource.words[11]=enabled;resource.words[12]=ids.shadow;resource.words[13]=ids.light;published=true;}
    static ActorShadowResourceConditions Conditions(GameResourceFrameView resource){
        ActorShadowResourceConditions out;std::copy_n(resource.words.begin()+40,32,out.pose_bounds.begin());
        out.mode=resource.words[6];out.previous_visible=resource.words[7];out.uv_time_scale=resource.words[39];
        out.loaded=resource.words[9]!=0;out.schema_present=resource.words[37]!=0;out.uv_list_present=resource.words[38]!=0;return out;
    }
    void Validate()const{
        Need(!closed&&resource.words[5]==main&&resource.words[12]==ids.shadow&&resource.words[13]==ids.light,"shadow resource binding retired or replaced");
    }
    struct Guard {bool& busy;explicit Guard(bool& value):busy(value){Need(!busy,"shadow binding reentry");busy=true;}~Guard(){busy=false;}};
    void CleanupCamera()override{mask.DeactivateCamera();}
    std::uint32_t InitCamera(std::uint32_t* image,std::uint32_t context,std::uint32_t shadow,std::uint32_t light,std::uint32_t* dimensions,std::uint32_t* target)override{
        Need(image==resource.words.data()+14&&context==ids.world&&shadow==ids.shadow&&light==ids.light&&dimensions==resource.words.data()+52&&target==resource.words.data()+56,"foreign shadow camera initialization");
        mask.ActivateCamera();return 1;
    }
    void RenderCameraScene(std::uint32_t* image,float,std::uint32_t* manager)override{
        profile::Scope timing("shadow.resource_scene");
        Need(image==resource.words.data()+14&&manager==resource.words.data(),"foreign shadow frame submission");
        const auto actual=pose();std::array<float,4> local{},target{};
        for(unsigned i=0;i<4;++i){local[i]=std::bit_cast<float>(resource.words[52+i]);target[i]=std::bit_cast<float>(resource.words[56+i]);}
        // A mask Camera::beginUpdate synchronizes librw's global dirty Frame
        // list too. Publish actual world ties in that list's order before the
        // auxiliary camera consumes it, just as before the main camera.
        { profile::Scope stage("shadow.world_sync"); world->Synchronize(); }
        profile::Scope stage("shadow.mask_total");
        if(resourceRoot)mask.RenderResourcePose(actual.frames,local,target);
        else mask.Render(actual.frames,actual.root,local,target);
    }
    bool FrustumTestSphere(std::uint32_t camera,std::uint32_t* sphere)override{
        Need(camera==cameraRole&&sphere==resource.words.data()+56,"foreign shadow frustum query");
        std::array<float,4> value;for(unsigned i=0;i<4;++i)value[i]=std::bit_cast<float>(sphere[i]);
        SphereVisibility visible;std::string error;if(!device.classifySphere(value,visible,error))throw std::runtime_error(error);
        return visible!=SphereVisibility::outside;
    }
    void RenderCameraRaw(std::uint32_t* image,std::uint32_t camera)override{
        Need(image==resource.words.data()+14&&camera==cameraRole&&settings,"foreign shadow render pass");
        std::array<float,4> target;for(unsigned i=0;i<4;++i)target[i]=std::bit_cast<float>(resource.words[56+i]);
        stats=mask.ProjectGround(*settings,[&](const auto& box,const auto& visit){world->QueryShadowGround(box,visit);},&target);
    }
    void Close(){
        if(closed)return;
        Validate();Guard guard(busy);Need(device.resourceChangesAllowed(),"shadow binding close during active frame");
        (void)resource.RenderCamera(0,ids.world,*this);
        resource.words[12]=resource.words[13]=0;closed=true;
    }
    ~Impl(){
        // Normal owners explicitly Close before retiring their context. Always
        // return our borrowed words during exception/lost-context destruction.
        if(!published)return;
        try{Close();}catch(...){
            const bool shadow=resource.words[12]==ids.shadow,light=resource.words[13]==ids.light;
            if(shadow&&light)resource.words[11]=0;
            if(shadow)resource.words[12]=0;
            if(light)resource.words[13]=0;
        }
    }
};
ActorShadowBinding::ActorShadowBinding(RenderBackend& backend,GameResourceManager& resource,const Actor& actor,
    std::shared_ptr<ShadowHookNames> names,ActorShadowIdentities ids,std::shared_ptr<SceneWorldRenderer> world,ActorShadowPoseSource pose,ShadowMaskSequenceOptions sequence)
    :ActorShadowBinding(backend,std::span<std::uint32_t>(resource.words),actor,std::move(names),ids,std::move(world),std::move(pose),sequence){}
ActorShadowBinding::ActorShadowBinding(RenderBackend& backend,std::span<std::uint32_t> resource,const Actor& actor,
    std::shared_ptr<ShadowHookNames> names,ActorShadowIdentities ids,std::shared_ptr<SceneWorldRenderer> world,ActorShadowPoseSource pose,ShadowMaskSequenceOptions sequence){
    Need(resource.size()==GameResourceFrameView::word_count,"shadow binding requires the complete canonical resource prefix");
    impl_=std::make_unique<Impl>(backend,GameResourceFrameView(resource.first<GameResourceFrameView::word_count>()),actor,std::move(names),ids,std::move(world),std::move(pose),sequence);
}
ActorShadowBinding::~ActorShadowBinding()=default;
ActorShadowBinding::ActorShadowBinding(std::unique_ptr<Impl> impl)noexcept:impl_(std::move(impl)){}
bool ActorShadowBinding::UsesCanonicalResource(std::span<std::uint32_t> words)const{
    auto& s=*impl_;s.Validate();Need(!s.busy&&!s.failed,"shadow canonical identity query during failed/active work");
    return words.size()==GameResourceFrameView::word_count&&words.data()==s.resource.words.data();
}
bool ActorShadowBinding::UsesPoseActor(const ActorRenderer& actor)const{
    auto& s=*impl_;s.Validate();Need(!s.busy&&!s.failed,"shadow pose identity query during failed/active work");return s.pose.UsesActor(actor);
}
const ActorShadowMask& ActorShadowBinding::BorrowFrameMask()const{
    auto& s=*impl_;s.Validate();Need(!s.busy&&!s.failed&&!s.rootPending&&s.device.resourceChangesAllowed(),"shadow Frame inventory requires ready idle binding");return s.mask;
}
ActorShadowBindingRuntimeState ActorShadowBinding::CaptureRuntimeState()const{
    auto& s=*impl_;s.Validate();Need(!s.busy&&!s.failed&&!s.rootPending&&s.device.resourceChangesAllowed(),"shadow binding checkpoint requires ready idle owner");
    ActorShadowBindingRuntimeState out;out.enabled=s.resource.words[11];out.resource=Impl::Conditions(s.resource);out.mask=s.mask.CaptureRuntimeState();out.resource_root=s.resourceRoot;
    Need((out.enabled!=0)==out.mask.camera.has_value(),"shadow binding checkpoint enable/camera mismatch");return out;
}
std::unique_ptr<ActorShadowBinding> ActorShadowBinding::RestoreRuntimeState(RenderBackend& backend,std::span<std::uint32_t> words,const Actor& actor,
    std::shared_ptr<ShadowHookNames> names,ActorShadowIdentities ids,std::shared_ptr<SceneWorldRenderer> world,ActorShadowPoseSource pose,const ActorShadowBindingRuntimeState& saved){
    Need(words.size()==GameResourceFrameView::word_count&&saved.version==1&&backend.device().resourceChangesAllowed(),"shadow binding restoration requires complete prefix/version and idle device");
    GameResourceFrameView resource(words.first<GameResourceFrameView::word_count>());
    Need(Impl::Conditions(resource)==saved.resource,"shadow binding restoration canonical conditions differ");
    Need(world&&!world->GraphicsAbandoned(),"shadow binding restoration needs live world");
    Need((saved.enabled!=0)==saved.mask.camera.has_value()&&((saved.enabled!=0)==saved.mask.has_image),"shadow binding restoration enable/image mismatch");
    auto next=std::make_unique<Impl>(backend,resource,actor,std::move(names),ids,std::move(world),std::move(pose),saved.mask.options,false);
    next->mask.RestoreRuntimeState(saved.mask);next->rootPending=saved.resource_root;
    auto result=std::unique_ptr<ActorShadowBinding>(new ActorShadowBinding(std::move(next)));
    result->impl_->Publish(saved.enabled);return result;
}
ActorSecondaryRootServices ActorShadowBinding::RootServices(){
    auto& s=*impl_;s.Validate();Need(!s.busy&&!s.failed&&!s.resourceRoot,"shadow root services already bound or unavailable");
    auto result=s.mask.RootServices();s.resourceRoot=true;s.rootPending=false;return result;
}
ActorFrameState ActorShadowBinding::BorrowRootFrameState()const{auto& s=*impl_;s.Validate();Need(!s.busy,"shadow root observation during mask work");return s.mask.BorrowRootFrameState();}
std::uint32_t ActorShadowBinding::Enable(std::uint32_t enabled){
    auto& s=*impl_;s.Validate();Need(!s.failed&&!s.rootPending,"failed shadow binding or pending root rebind");Impl::Guard guard(s.busy);
    try{return s.resource.RenderCamera(enabled,s.ids.world,s);}catch(...){s.failed=true;throw;}
}
void ActorShadowBinding::RebindWorld(std::shared_ptr<SceneWorldRenderer> world,std::uint32_t identity){
    auto& s=*impl_;s.Validate();
    Need(!s.busy&&!s.failed&&!s.rootPending&&!s.resource.words[11]&&s.device.resourceChangesAllowed(),"shadow world handoff requires an idle disabled camera");
    Need(world&&identity&&!world->GraphicsAbandoned(),"shadow world handoff requires a live destination and identity");
    s.world=std::move(world);s.ids.world=identity;
}
bool ActorShadowBinding::Update(float elapsed,IRwDictSchemaUpdateRuntime& schema){
    auto& s=*impl_;s.Validate();Need(!s.failed&&!s.rootPending&&std::isfinite(elapsed)&&elapsed>=0,"invalid or failed shadow resource update/root rebind");Impl::Guard guard(s.busy);
    try{return s.resource.UpdateAndRenderClump(elapsed,s,schema);}catch(...){s.failed=true;throw;}
}
bool ActorShadowBinding::Render(const ShadowGroundSettings& settings,ShadowProjectionStats& stats){
    auto& s=*impl_;s.Validate();Need(!s.failed&&!s.rootPending,"failed shadow binding or pending root rebind");Impl::Guard guard(s.busy);
    s.stats={};s.settings=&settings;
    struct Reset {const ShadowGroundSettings*& settings;~Reset(){settings=nullptr;}} reset{s.settings};
    try{const bool result=s.resource.RenderClump2(Impl::cameraRole,s);stats=s.stats;return result;}catch(...){s.failed=true;throw;}
}
RenderTexture& ActorShadowBinding::Image(){auto& s=*impl_;s.Validate();Need(!s.busy&&!s.failed&&!s.rootPending,"invalid shadow image access/root rebind");return s.mask.Image();}
void ActorShadowBinding::Close(){impl_->Close();}
bool ActorShadowBinding::Failed()const{return impl_->failed;}
}
