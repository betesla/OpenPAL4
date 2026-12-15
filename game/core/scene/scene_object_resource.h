#pragma once
#include "core/characters/actor_pose_events.h"
#include "core/characters/actor_renderer.h"
#include "core/scene/scene_world_renderer.h"
#include "core/characters/actor_shadow_binding.h"
#include "core/characters/actor_resource_storage.h"
namespace pal4::portable {
struct SceneObjectState;
// Component checkpoint for a real scene owner. Global Frame order and world
// membership remain with the coordinating scene checkpoint.
struct SceneObjectGraphicsRuntimeState {
    ActorRuntimeState actor;
    std::optional<ActorShadowBindingRuntimeState> shadow;
    bool operator==(const SceneObjectGraphicsRuntimeState&)const=default;
};
// One actual built Clump and its world membership. Retire before device/context
// retirement; replacing a scene's caller must not invalidate these resources.
class SceneObjectResource {
public:
    virtual ~SceneObjectResource()=default;
    virtual ActorPoseConsumer AnimationConsumer()=0;
    virtual void InitializeActorResource(std::span<std::uint32_t>){throw std::logic_error("canonical actor resource initialization unavailable");}
    virtual void AdoptActorResource(std::span<std::uint32_t>,bool){throw std::logic_error("canonical actor resource restoration unavailable");}
    virtual void AdoptActorResourceWithShadow(std::span<std::uint32_t>,bool,std::unique_ptr<ActorShadowBinding>){throw std::logic_error("canonical shadow actor restoration unavailable");}
    virtual std::optional<ActorShadowBindingRuntimeState> CaptureShadowState()const{throw std::logic_error("scene shadow checkpoint unavailable");}
    // Synchronous read-only inventory borrow, invalid after owner retirement.
    virtual const ActorShadowMask* BorrowShadowFrameMask()const{throw std::logic_error("scene shadow Frame inventory unavailable");}
    virtual bool ActorUvAbsenceVerified()const noexcept{return false;}
    virtual bool UsesCanonicalResource(std::span<const std::uint32_t>)const noexcept{return false;}
    virtual bool RetainsCanonicalStorage(const std::shared_ptr<ActorResourceStorage>&)const noexcept{return false;}
    virtual void SetActorPosition(std::array<float,3>){throw std::logic_error("canonical actor position unavailable");}
    virtual void SetActorRotation(std::array<float,3>){throw std::logic_error("canonical actor rotation unavailable");}
    virtual void SetMaterialColor(std::uint32_t){throw std::logic_error("scene actor material color unavailable");}
    virtual void SetFaceTexture(const Texture&,std::string_view){throw std::logic_error("scene actor face texture unavailable");}
    virtual void RestoreFaceTexture(){throw std::logic_error("scene actor face texture restore unavailable");}
    virtual void SetLegTexture(const Texture&,std::string_view){throw std::logic_error("scene actor leg texture unavailable");}
    virtual void RestoreLegTexture(){throw std::logic_error("scene actor leg texture unavailable");}
    using SphereAdmission=std::function<bool(const std::array<float,4>&)>;
    // Original resource body policy owns cached visibility; the scene supplies
    // its actual current camera and actual draw, without exposing native APIs.
    virtual bool RenderActorBody(const SphereAdmission&,const std::function<void()>&){throw std::logic_error("canonical actor body rendering unavailable");}
    virtual std::uint32_t SetShadowEnabled(bool){return 0;}
    virtual bool HasShadowResources()const noexcept{return false;}
    virtual ActorPoseView BorrowActorPose()const{throw std::logic_error("actual actor pose unavailable");}
    virtual ActorMatrixState ResourceRootTransform()const{throw std::logic_error("actual actor root state unavailable");}
    virtual bool UpdateActorResources(float){throw std::logic_error("actor resource update unavailable");}
    virtual RenderTexture& ShadowImage(){throw std::logic_error("actor shadow image unavailable");}
    virtual bool RenderActorShadow(const ShadowGroundSettings&,ShadowProjectionStats&){throw std::logic_error("actor shadow projection unavailable");}
    virtual void SetRoot(std::array<float,3> position,std::array<float,3> rotation,
                         float scale,bool update_objects)=0;
    virtual const Matrix& Model()const=0;
    virtual void EnterWorld()=0;
    virtual void LeaveWorld()=0;
    // Persistent actor scene handoff, after leave/camera disable. The owner
    // keeps its canonical storage, pose producer and shadow Clump/light.
    virtual void RebindWorld(std::shared_ptr<SceneWorldRenderer>,std::uint32_t){throw std::logic_error("persistent actor world handoff unavailable");}
    virtual SceneWorldActorHandle WorldHandle()const=0;
    virtual void SetFrustumCallbacks(bool){throw std::logic_error("scene resource frustum callbacks unavailable");}
    virtual bool FrustumCollisionAllowed()const{throw std::logic_error("scene resource frustum query unavailable");}
    virtual std::optional<ClumpCollisionHit> IntersectLine(std::array<float,3>,std::array<float,3>)const{throw std::logic_error("scene resource original Clump line query unavailable");}
    virtual std::vector<std::vector<CollisionTriangle>> CollisionTriangles()const{throw std::logic_error("scene resource collision triangles unavailable");}
    virtual rw_math::RotationQueryResult QueryRootRotation()const{throw std::logic_error("scene resource root rotation query unavailable");}
    virtual Matrix ApplyCarriedRootEvent(const ActorRootEvent&){throw std::logic_error("scene resource carried root unavailable");}
    virtual bool CanRetireGraphics(std::size_t)const{return false;}
    virtual ActorRuntimeState CaptureGraphicsState()const{throw std::logic_error("scene object graphics checkpoint unavailable");}
    // Explicit coordinated path; ordinary APIs continue to reject shadows.
    virtual SceneObjectGraphicsRuntimeState CaptureGraphicsStateWithShadow()const{throw std::logic_error("complete scene graphics checkpoint unavailable");}
    virtual bool CanRetireGraphicsWithShadow(std::size_t)const{return false;}
    virtual void RetireGraphicsWithShadow(){throw std::logic_error("complete scene graphics retirement unavailable");}
    virtual bool GraphicsRetired()const noexcept{return false;}
    virtual void RetireGraphics(){throw std::logic_error("scene object graphics retirement unavailable");}
    virtual bool CanAbandonGraphics(std::size_t)const noexcept{return false;}
    virtual void AbandonGraphics(){throw std::logic_error("scene object abandoned retirement unavailable");}
};
// A prepared resource borrows an already restored world entry. Aborting it must
// leave that entry intact; Commit transfers retirement responsibility only.
class RestoredSceneObjectResource:public SceneObjectResource {
public:
    virtual bool PreparedForResume()const noexcept=0;
private:
    friend class SceneObjects;
    friend class SceneNpcs;
    friend class SceneNpcGraphicsResume;
    friend class SceneObjectGraphicsResume;
    friend class PlayerGraphicsResume;
    virtual void CommitResume()noexcept=0;
};
using SceneObjectResourceFactory=std::function<std::shared_ptr<SceneObjectResource>(std::size_t,const SceneObjectState&)>;
using SceneObjectResourceRestoreFactory=std::function<std::shared_ptr<RestoredSceneObjectResource>(std::size_t,const SceneObjectState&,const Matrix&)>;
// Reuses portable renderer/world interfaces; no native graphics handles escape.
struct SceneActorResourceServices {
    // Optional shared lifetime for persistent canonical state. Initialization
    // must borrow this very allocation, never a second resource record.
    std::shared_ptr<ActorResourceStorage> canonical_storage;
    // Set only after the creating loader checked the original member/slots.
    bool uv_absence_verified{};
    std::function<std::unique_ptr<ActorShadowBinding>(std::span<std::uint32_t>,std::shared_ptr<ActorRenderer>)> create_shadow;
};
std::shared_ptr<SceneObjectResource> BindSceneObjectResource(
    std::shared_ptr<ActorRenderer>,std::shared_ptr<SceneWorldRenderer>,bool animated=true,SceneActorResourceServices={});
std::shared_ptr<RestoredSceneObjectResource> RestoreSceneObjectResource(
    std::shared_ptr<ActorRenderer>,std::shared_ptr<SceneWorldRenderer>,const Matrix&,
    SceneWorldActorHandle,bool animated=true);
// Prepared batch candidate borrowing the actual CPU owner's canonical prefix.
// That allocation must outlive the candidate. An aborted candidate leaves its
// imported world entry intact and returns its newly issued shadow identities.
std::shared_ptr<RestoredSceneObjectResource> RestoreCanonicalSceneObjectResource(
    std::shared_ptr<ActorRenderer>,std::shared_ptr<SceneWorldRenderer>,const Matrix&,
    SceneWorldActorHandle,std::span<std::uint32_t>,const ActorRuntimeState& expectedMain,
    std::unique_ptr<ActorShadowBinding>,bool uv_absence_verified,bool animated=true);
std::shared_ptr<RestoredSceneObjectResource> RestoreCanonicalSceneObjectResource(
    std::shared_ptr<ActorRenderer>,std::shared_ptr<SceneWorldRenderer>,const Matrix&,
    SceneWorldActorHandle,std::shared_ptr<ActorResourceStorage>,const ActorRuntimeState& expectedMain,
    std::unique_ptr<ActorShadowBinding>,bool uv_absence_verified,bool animated=true);
// Publish a fully verified restored canonical actor outside the world. Does
// not synthesize an entry event; callers use normal EnterWorld afterwards.
// Consumes a newly restored shadow binding (if any) and its canonical storage.
std::shared_ptr<SceneObjectResource> BindRestoredCanonicalActorResource(
    std::shared_ptr<ActorRenderer>,std::shared_ptr<SceneWorldRenderer>,
    std::shared_ptr<ActorResourceStorage>,const ActorRuntimeState& expectedMain,
    std::unique_ptr<ActorShadowBinding>,bool uv_absence_verified,bool animated=true);
}
