#include "core/scene/scene_object_resource.h"
#include "core/characters/actor_root_events.h"
#include "core/characters/actor_resource_pose.h"
#include "core/resources/game_resource_frame_view.h"
#include <optional>
#include <stdexcept>
#include <utility>
#include <bit>
#include <cmath>
#include <exception>
#include <algorithm>
namespace pal4::portable {
namespace {
void Check(bool b,const char* message){if(!b)throw std::logic_error(message);}
class BoundResource final:public RestoredSceneObjectResource {
    std::shared_ptr<ActorRenderer> actor_;
    std::shared_ptr<SceneWorldRenderer> world_;
    ActorRootConsumer root_;
    std::unique_ptr<ActorResourcePose> pose_;
    std::span<std::uint32_t> resource_;
    SceneActorResourceServices services_;
    std::unique_ptr<ActorShadowBinding> shadow_;
    ActorSecondaryRootServices shadow_root_;
    ActorPoseConsumer animation_;
    std::optional<Matrix> model_;
    SceneWorldActorHandle handle_{};
    bool animation_allowed_{},animation_taken_{};
    bool prepared_{},owns_entry_{true},retired_{};
    bool frustum_controlled_{};
    bool body_rendering_{};
    std::weak_ptr<unsigned> animation_borrow_;
public:
    BoundResource(std::shared_ptr<ActorRenderer> actor,std::shared_ptr<SceneWorldRenderer> world,bool animated,SceneActorResourceServices services)
        :actor_(std::move(actor)),world_(std::move(world)),services_(std::move(services)),animation_allowed_(animated){
        Check(bool(actor_)&&bool(world_),"scene object requires actual actor and world resources");
        root_=actor_->OriginalRootConsumer();
    }
    BoundResource(std::shared_ptr<ActorRenderer> actor,std::shared_ptr<SceneWorldRenderer> world,const Matrix& model,SceneWorldActorHandle handle,bool animated)
        :actor_(std::move(actor)),world_(std::move(world)),animation_allowed_(animated),prepared_(true),owns_entry_(false){
        Check(bool(actor_)&&bool(world_),"restored scene object needs actor and world");
        for(float value:model)Check(std::isfinite(value),"restored scene object has nonfinite model");
        Check(model[3]==0&&model[7]==0&&model[11]==0&&model[15]==1,"restored scene object model is not affine");
        const auto saved=actor_->CaptureRuntimeState();unsigned word{};
        frustum_controlled_=std::any_of(saved.native.frustum_callbacks.begin(),saved.native.frustum_callbacks.end(),[](const auto& value){return value.saved_callback!=0;});
        for(unsigned component:{0u,1u,2u,4u,5u,6u,8u,9u,10u,12u,13u,14u})Check(std::bit_cast<std::uint32_t>(model[component])==saved.instance.components[word++],"restored scene object model differs from its native resource");
        Check(actor_->WorldBindingCount()==(handle.value?1u:0u)&&world_->ActorHandle(*actor_)==handle,"restored scene object handle belongs to a different resource");
        root_=actor_->OriginalRootConsumer();model_=model;handle_=handle;
    }
    ~BoundResource()override{
        if(owns_entry_){LeaveWorld();if(!retired_&&frustum_controlled_)actor_->SetFrustumCallbacks(false);}
        pose_.reset();shadow_root_={};shadow_.reset();
    }
    ActorPoseConsumer AnimationConsumer()override{
        Check(!retired_&&animation_allowed_&&!animation_taken_,"scene object animation consumer absent or already borrowed");
        auto consumer=actor_->OriginalAnimationConsumer();
        auto lease=std::make_shared<unsigned>(0);animation_borrow_=lease;
        animation_=consumer;animation_taken_=true;
        return [consumer=std::move(consumer),lease=std::move(lease)](const ActorPoseEvent& event){(void)lease;return consumer(event);};
    }
    void InitializeActorResource(std::span<std::uint32_t> words)override{
        Check(!retired_&&!prepared_&&!pose_&&!model_&&!animation_taken_,"canonical actor resource initialization order");
        Check(!services_.canonical_storage||(words.data()==services_.canonical_storage->data()&&words.size()==services_.canonical_storage->size()),"canonical actor storage owner differs from borrowed prefix");
        ActorSecondaryRootServices secondary{
            [this](const ActorMatrixState& matrix){Check(bool(shadow_root_.set_transform),"actor shadow root owner missing");shadow_root_.set_transform(matrix);},
            [this]{Check(bool(shadow_root_.update_objects),"actor shadow root owner missing");shadow_root_.update_objects();}};
        auto pose=std::make_unique<ActorResourcePose>(words,actor_,root_,std::move(secondary));pose->Initialize();
        if(services_.create_shadow){shadow_=services_.create_shadow(words,actor_);Check(bool(shadow_),"present actor shadow source returned no owner");shadow_root_=shadow_->RootServices();}
        model_=actor_->BorrowCurrentPose().root;pose_=std::move(pose);resource_=words;
    }
    bool ActorUvAbsenceVerified()const noexcept override{return services_.uv_absence_verified;}
    bool UsesCanonicalResource(std::span<const std::uint32_t> words)const noexcept override{
        return !retired_&&pose_&&words.size()==92&&words.size()==resource_.size()&&words.data()==resource_.data();
    }
    bool RetainsCanonicalStorage(const std::shared_ptr<ActorResourceStorage>& words)const noexcept override{
        const auto& held=services_.canonical_storage;
        return words&&held&&UsesCanonicalResource(*words)&&held==words&&!held.owner_before(words)&&!words.owner_before(held);
    }
    void AdoptActorResource(std::span<std::uint32_t> words,bool uv_absence_verified)override{
        Check(!retired_&&prepared_&&!pose_&&!animation_taken_,"canonical actor resource restoration order");
        auto pose=std::make_unique<ActorResourcePose>(words,actor_,root_);pose->AdoptRestored();pose_=std::move(pose);resource_=words;services_.uv_absence_verified=uv_absence_verified;
    }
    void AdoptActorResourceWithShadow(std::span<std::uint32_t> words,bool uv_absence_verified,std::unique_ptr<ActorShadowBinding> shadow)override{
        Check(!retired_&&prepared_&&!pose_&&!animation_taken_&&!shadow_&&shadow,"canonical shadow restoration order");
        Check(shadow->UsesCanonicalResource(words),"restored shadow borrows a different canonical resource");
        Check(shadow->UsesPoseActor(*actor_),"restored shadow borrows a different or unverified main actor");
        auto secondary=shadow->RootServices();
        auto pose=std::make_unique<ActorResourcePose>(words,actor_,root_,secondary);pose->AdoptRestoredWithSecondary();
        (void)shadow->CaptureRuntimeState(); // Confirm root adoption and healthy idle ownership before publishing.
        pose_=std::move(pose);shadow_root_=std::move(secondary);shadow_=std::move(shadow);resource_=words;services_.uv_absence_verified=uv_absence_verified;
    }
    std::optional<ActorShadowBindingRuntimeState> CaptureShadowState()const override{
        Check(!retired_&&!body_rendering_,"scene shadow checkpoint requires live idle owner");
        if(shadow_)return shadow_->CaptureRuntimeState();
        return {};
    }
    const ActorShadowMask* BorrowShadowFrameMask()const override{
        Check(!retired_&&!body_rendering_,"scene shadow Frame inventory requires live idle owner");return shadow_?&shadow_->BorrowFrameMask():nullptr;
    }
    void RetainCanonicalStorage(std::shared_ptr<ActorResourceStorage> words){
        Check(words&&resource_.data()==words->data()&&resource_.size()==words->size(),"restored canonical storage identity differs");services_.canonical_storage=std::move(words);
    }
    void SetActorPosition(std::array<float,3> value)override{
        Check(!retired_&&!prepared_&&!body_rendering_&&bool(pose_),"canonical actor position requires idle live owner");
        pose_->Position(value);model_=actor_->BorrowCurrentPose().root;
    }
    void SetMaterialColor(std::uint32_t color)override{
        Check(!retired_&&!prepared_&&!body_rendering_,"scene actor material update requires live idle owner");
        actor_->SetMaterialColor(color);actor_->RefreshAlphaBindings();
    }
    void SetFaceTexture(const Texture& texture,std::string_view name)override{
        Check(!retired_&&!prepared_,"scene actor face texture owner unavailable");actor_->SetFaceTexture(texture,name);
    }
    void RestoreFaceTexture()override{Check(!retired_&&!prepared_,"scene actor face texture owner unavailable");actor_->RestoreFaceTexture();}
    void SetLegTexture(const Texture& texture,std::string_view name)override{
        Check(!retired_&&!prepared_&&!body_rendering_,"scene actor leg texture owner unavailable");
        actor_->SetLegTexture(texture,name);
    }
    void RestoreLegTexture()override{
        Check(!retired_&&!prepared_&&!body_rendering_,"scene actor leg texture owner unavailable");
        actor_->RestoreLegTexture();
    }
    void SetActorRotation(std::array<float,3> value)override{
        Check(!retired_&&!prepared_&&!body_rendering_&&bool(pose_),"canonical actor rotation requires idle live owner");
        pose_->Rotation(value);model_=actor_->BorrowCurrentPose().root;
    }
    bool RenderActorBody(const SphereAdmission& admit,const std::function<void()>& draw)override{
        Check(!retired_&&!prepared_&&!body_rendering_&&pose_&&resource_.size()==92&&admit&&draw,"canonical actor body requires idle actual camera/draw owners");
        body_rendering_=true;struct Guard{bool& value;~Guard(){value=false;}} guard{body_rendering_};
        struct Runtime final:GameResourceManagerRuntimeStub {
            std::span<std::uint32_t> words;const SphereAdmission& admit;const std::function<void()>& draw;
            Runtime(std::span<std::uint32_t> w,const SphereAdmission& a,const std::function<void()>& d):words(w),admit(a),draw(d){}
            bool FrustumTestSphere(std::uint32_t camera,std::uint32_t* source)override{
                Check(camera==1&&source==words.data()+56,"foreign actor body camera/sphere");
                std::array<float,4> sphere;for(unsigned i=0;i<4;++i)sphere[i]=std::bit_cast<float>(source[i]);
                return admit(sphere);
            }
            void RenderClumpRaw(std::uint32_t clump)override{Check(clump==words[5],"foreign actor body draw");draw();}
        } runtime(resource_,admit,draw);
        return GameResourceFrameView(resource_.first<92>()).RenderClump(1,runtime);
    }
    bool HasShadowResources()const noexcept override{return bool(shadow_);}
    ActorPoseView BorrowActorPose()const override{Check(!retired_&&!prepared_&&pose_,"actual actor pose is retired or not committed");return actor_->BorrowCurrentPose();}
    ActorMatrixState ResourceRootTransform()const override{Check(!retired_&&!prepared_&&pose_,"actual actor root state is retired or not committed");return actor_->ResourceRootTransform();}
    std::uint32_t SetShadowEnabled(bool enabled)override{
        Check(!retired_&&!prepared_&&!body_rendering_,"actor shadow activation during rendering/retirement");
        return shadow_?shadow_->Enable(enabled?1:0):0;
    }
    bool UpdateActorResources(float elapsed)override{
        Check(!retired_&&!prepared_&&!body_rendering_&&pose_&&services_.uv_absence_verified&&resource_[37]==0&&resource_[38]==0,"actor resource update requires actual bound schema or verified absence");
        Check(std::isfinite(elapsed)&&elapsed>=0,"invalid actor resource elapsed");
        struct NoUv final:IRwDictSchemaUpdateRuntime {
            std::uint32_t ReadWord(std::uint32_t)override{throw std::logic_error("unexpected absent actor UV material");}
            std::uint32_t ListBegin(std::uint32_t)override{throw std::logic_error("unexpected absent actor UV list");}
            std::uint32_t ListEnd(std::uint32_t)override{throw std::logic_error("unexpected absent actor UV list");}
            void AdvanceUVAnim(std::uint32_t,float)override{throw std::logic_error("unbound actor UV animation");}
            void ApplyUVAnim(std::uint32_t)override{throw std::logic_error("unbound actor UV animation");}
        } schema;
        if(shadow_)return shadow_->Update(elapsed,schema);
        struct NoShadow final:IGameResourceFrameRuntime {void RenderCameraScene(std::uint32_t*,float,std::uint32_t*)override{throw std::logic_error("unbound actor shadow update");}} runtime;
        return GameResourceFrameView(resource_.first<92>()).UpdateAndRenderClump(elapsed,runtime,schema);
    }
    RenderTexture& ShadowImage()override{Check(bool(shadow_),"actor has no shadow owner");return shadow_->Image();}
    bool RenderActorShadow(const ShadowGroundSettings& settings,ShadowProjectionStats& stats)override{
        Check(!retired_&&!prepared_&&!body_rendering_&&shadow_,"actor shadow projection owner unavailable");return shadow_->Render(settings,stats);
    }
    void SetRoot(std::array<float,3> position,std::array<float,3> rotation,float scale,bool update)override{
        Check(!retired_&&!prepared_&&!pose_,"scene object root is retired, canonical or not committed");
        model_=RebuildActorRootFrame(root_,position,rotation,{scale,scale,scale},update);
    }
    const Matrix& Model()const override{Check(model_.has_value(),"scene object root has not been initialized");return *model_;}
    void EnterWorld()override{
        Check(!retired_&&!prepared_,"scene object graphics are retired or not committed");
        Check(model_.has_value()&&!handle_.value,"scene object world entry is premature or duplicated");
        ActorRenderer* actor=actor_.get();const auto handles=world_->AttachActors(std::span<ActorRenderer* const>(&actor,1));
        Check(handles.size()==1&&handles[0].value,"scene object world did not return its actual entry handle");handle_=handles[0];
    }
    void LeaveWorld()override{if(handle_.value){Check(owns_entry_,"prepared resource does not own its imported entry");world_->DetachActors(std::span<const SceneWorldActorHandle>(&handle_,1));handle_={};}}
    void RebindWorld(std::shared_ptr<SceneWorldRenderer> world,std::uint32_t identity)override{
        Check(!retired_&&!prepared_&&!body_rendering_&&pose_&&!handle_.value&&actor_->WorldBindingCount()==0,
              "persistent actor world handoff requires an idle detached canonical owner");
        Check(world&&identity&&!world->GraphicsAbandoned(),"persistent actor world handoff requires a live destination and identity");
        (void)actor_->CaptureRuntimeState(); // Reject an active frame/lost device before publishing either world.
        if(shadow_)shadow_->RebindWorld(world,identity);
        world_=std::move(world);
    }
    SceneWorldActorHandle WorldHandle()const override{return handle_;}
    void SetFrustumCallbacks(bool enabled)override{
        Check(!retired_&&!prepared_,"scene object frustum binding is retired or not committed");
        actor_->SetFrustumCallbacks(enabled);frustum_controlled_=true;
    }
    bool FrustumCollisionAllowed()const override{
        Check(!retired_&&!prepared_,"scene object frustum query is retired or not committed");return actor_->FrustumCollisionAllowed();
    }
    std::optional<ClumpCollisionHit> IntersectLine(std::array<float,3> start,std::array<float,3> end)const override{
        Check(!retired_&&!prepared_,"scene object collision query is retired or not committed");return actor_->IntersectLine(start,end);
    }
    std::vector<std::vector<CollisionTriangle>> CollisionTriangles()const override{
        Check(!retired_&&!prepared_,"scene object collision query is retired or not committed");return actor_->CollisionTriangles();
    }
    rw_math::RotationQueryResult QueryRootRotation()const override{
        Check(!retired_&&!prepared_,"scene object root query is retired or not committed");return actor_->QueryRootRotation();
    }
    Matrix ApplyCarriedRootEvent(const ActorRootEvent& event) override{
        Check(!retired_&&!prepared_&&!body_rendering_&&pose_&&root_,
            "carried player root requires the live canonical pose resource");
        Check(event.operation==ActorRootOperation::matrix_translate ||
            event.operation==ActorRootOperation::matrix_rotate ||
            event.operation==ActorRootOperation::update_objects,"invalid LocalFloat root operation");
        const auto model=root_(event);
        if(event.operation==ActorRootOperation::update_objects)model_=model;
        return model;
    }
    bool CanRetireGraphics(std::size_t expected)const override{
        if(retired_||prepared_||body_rendering_||shadow_||animation_borrow_.use_count()!=static_cast<long>(expected))return false;
        (void)actor_->CaptureRuntimeState(); // Also enforces idle/current device.
        return actor_->WorldBindingCount()==(handle_.value?1u:0u)&&world_->ActorHandle(*actor_)==handle_;
    }
    bool GraphicsRetired()const noexcept override{return retired_;}
    ActorRuntimeState CaptureGraphicsState()const override{Check(!retired_&&!shadow_,"scene object checkpoint does not cover active shadow owners");return actor_->CaptureRuntimeState();}
    SceneObjectGraphicsRuntimeState CaptureGraphicsStateWithShadow()const override{
        Check(!retired_&&!body_rendering_,"complete scene checkpoint requires live idle owner");
        SceneObjectGraphicsRuntimeState saved{actor_->CaptureRuntimeState(),CaptureShadowState()};
        if(shadow_)Check(pose_&&resource_.size()==92&&shadow_->UsesCanonicalResource(resource_)&&shadow_->UsesPoseActor(*actor_),"scene shadow checkpoint has foreign canonical or pose owner");
        return saved;
    }
    bool CanRetireGraphicsWithShadow(std::size_t expected)const override{
        if(retired_||prepared_||body_rendering_||animation_borrow_.use_count()!=static_cast<long>(expected))return false;
        (void)CaptureGraphicsStateWithShadow();
        return actor_->WorldBindingCount()==(handle_.value?1u:0u)&&world_->ActorHandle(*actor_)==handle_;
    }
    void RetireGraphicsWithShadow()override{
        Check(CanRetireGraphicsWithShadow(0),"complete scene retirement needs idle actual owners and detached producers");
        // Detach actual world membership before releasing producers/resources.
        // Close runs the existing camera cleanup against this canonical prefix.
        LeaveWorld();
        if(shadow_)shadow_->Close();
        animation_={};pose_.reset();shadow_root_={};shadow_.reset();
        root_={};actor_.reset();world_.reset();services_.create_shadow={};resource_={};retired_=true;
    }
    void RetireGraphics()override{
        Check(CanRetireGraphics(0),"scene object still has animation borrowers or cannot retire");
        LeaveWorld();animation_={};pose_.reset();root_={};actor_.reset();world_.reset();retired_=true;
    }
    bool PreparedForResume()const noexcept override{return prepared_&&!retired_;}
    bool CanAbandonGraphics(std::size_t expected)const noexcept override{
        return !retired_&&!prepared_&&!shadow_&&world_&&world_->GraphicsAbandoned()&&animation_borrow_.use_count()==static_cast<long>(expected);
    }
    void AbandonGraphics()override{
        Check(CanAbandonGraphics(0),"abandoned object retirement requires notified loss and detached producers");
        if(handle_.value){world_->AbandonActors(std::span<const SceneWorldActorHandle>(&handle_,1));handle_={};}
        animation_={};pose_.reset();root_={};actor_.reset();world_.reset();retired_=true;
    }
    void CommitResume()noexcept override{if(!prepared_)std::terminate();prepared_=false;owns_entry_=true;}
};
}
std::shared_ptr<SceneObjectResource> BindSceneObjectResource(std::shared_ptr<ActorRenderer> actor,std::shared_ptr<SceneWorldRenderer> world,bool animated,SceneActorResourceServices services){
    return std::make_shared<BoundResource>(std::move(actor),std::move(world),animated,std::move(services));
}
std::shared_ptr<RestoredSceneObjectResource> RestoreSceneObjectResource(std::shared_ptr<ActorRenderer> actor,std::shared_ptr<SceneWorldRenderer> world,const Matrix& model,SceneWorldActorHandle handle,bool animated){
    return std::make_shared<BoundResource>(std::move(actor),std::move(world),model,handle,animated);
}
std::shared_ptr<RestoredSceneObjectResource> RestoreCanonicalSceneObjectResource(std::shared_ptr<ActorRenderer> actor,std::shared_ptr<SceneWorldRenderer> world,
    const Matrix& model,SceneWorldActorHandle handle,std::span<std::uint32_t> words,const ActorRuntimeState& expected,
    std::unique_ptr<ActorShadowBinding> shadow,bool uv_absence_verified,bool animated){
    Check(actor&&world&&!world->GraphicsAbandoned(),"prepared canonical actor needs actual live owners");
    Check(actor->CaptureRuntimeState()==expected,"prepared canonical actor differs from verified main checkpoint");
    auto resource=std::make_shared<BoundResource>(std::move(actor),std::move(world),model,handle,animated);
    if(shadow)resource->AdoptActorResourceWithShadow(words,uv_absence_verified,std::move(shadow));
    else resource->AdoptActorResource(words,uv_absence_verified);
    return resource;
}
std::shared_ptr<RestoredSceneObjectResource> RestoreCanonicalSceneObjectResource(std::shared_ptr<ActorRenderer> actor,std::shared_ptr<SceneWorldRenderer> world,
    const Matrix& model,SceneWorldActorHandle handle,std::shared_ptr<ActorResourceStorage> words,const ActorRuntimeState& expected,
    std::unique_ptr<ActorShadowBinding> shadow,bool uv_absence_verified,bool animated){
    Check(bool(words),"prepared canonical storage owner missing");
    auto resource=RestoreCanonicalSceneObjectResource(std::move(actor),std::move(world),model,handle,std::span<std::uint32_t>(*words),expected,
        std::move(shadow),uv_absence_verified,animated);
    std::static_pointer_cast<BoundResource>(resource)->RetainCanonicalStorage(std::move(words));return resource;
}
std::shared_ptr<SceneObjectResource> BindRestoredCanonicalActorResource(std::shared_ptr<ActorRenderer> actor,std::shared_ptr<SceneWorldRenderer> world,
    std::shared_ptr<ActorResourceStorage> storage,const ActorRuntimeState& expected,std::unique_ptr<ActorShadowBinding> shadow,bool uv_absence_verified,bool animated){
    Check(actor&&world&&storage&&!world->GraphicsAbandoned(),"restored canonical actor needs actual live owners/storage");
    Check(actor->CaptureRuntimeState()==expected,"restored canonical actor differs from verified main checkpoint");
    Check(actor->WorldBindingCount()==0&&!world->ActorHandle(*actor).value,"restored canonical actor must be detached");
    const auto model=actor->BorrowCurrentPose().root;
    auto resource=std::make_shared<BoundResource>(actor,world,model,SceneWorldActorHandle{},animated);
    if(shadow)resource->AdoptActorResourceWithShadow(*storage,uv_absence_verified,std::move(shadow));
    else resource->AdoptActorResource(*storage,uv_absence_verified);
    resource->RetainCanonicalStorage(std::move(storage));resource->CommitResume();return resource;
}
}
