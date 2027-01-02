#pragma once
#include "core/characters/actor.h"
#include "core/scene/clump_collision.h"
#include "core/scene/world.h"
#include "core/compat/rw_math_compat.h"
#include "core/characters/actor_pose_events.h"
#include "core/characters/actor_root_events.h"
#include "core/effects/portable_shadow_light.h"
#include "core/effects/render_submission.h"
#include "core/characters/actor_runtime_state.h"
#include "core/effects/shadow_actor_runtime_state.h"
#include "core/characters/actor_atomic_appearance.h"
#include <functional>
#include <span>
#include <stdexcept>

namespace pal4 { struct BaseObjectState; }
namespace pal4::portable {
class SceneRenderQueue;
class SceneHandServices {
public:
    virtual ~SceneHandServices()=default;
    virtual void AddToWorld()=0;
    virtual void RemoveFromWorld()=0;
    virtual std::array<std::uint32_t,2> CreateEffect(std::string_view)=0;
    virtual bool EffectNeedsUpdate(std::array<std::uint32_t,2>)=0;
    virtual std::array<std::uint32_t,2> StopEffect(std::array<std::uint32_t,2>)=0;
    virtual void PauseEffect(std::array<std::uint32_t,2>)=0;
    virtual void SetEffectTransform(const Matrix&)=0;
};
class ActorSceneHandAttachment {
public:
    virtual ~ActorSceneHandAttachment()=default;
    virtual void Synchronize()=0;
    virtual void Close()=0;
};
class ActorHandAttachment {
public:
    virtual ~ActorHandAttachment()=default;
    virtual void Synchronize()=0;
    virtual void Close()=0;
};
struct ActorRenderOptions {
    // Original load-time8449 bindings select delayed Atomics. The caller owns
    // queue phase composition; the backend freezes resource/pose/appearance.
    SceneRenderQueue* alpha_queue{};
    std::function<void(const SceneSubmission&)> submission_observer;
    // Original callback stage, before this Atomic's8449 queue submission.
    // Mutually exclusive with a precomputed appearance span. The backend
    // freezes only this Atomic's returned materials for any deferred draw.
    ActorAtomicAppearance atomic_appearance{};
    // Only ordinary field NPCs may resolve distant cutout layers as a unit.
    bool allowDistantBatch{};
};
struct ActorRenderStats {
    std::size_t frames{}, source_palettes{}, atomics{}, triangles{}, textures{};
    std::size_t max_geometry_used_bones{}, max_batch_bones{};
    std::vector<std::size_t> geometry_used_bones;
    bool native_dff{}; // Diagnostic: original stream owns indexed GPU geometry.
    // Load-time original8449 binding in original prepend Atomic order; this
    // is not a list of current blended/visible draws or an ordering override.
    std::vector<bool> original_alpha_queue;
    // Cumulative backend work, excluding normal producer pose updates. Counts
    // actual matrix assignments for frozen draw application AND restoration.
    std::uint64_t frozen_pose_matrix_writes{},frozen_atomic_draws{};
};
// Synchronous numeric view of the actual current resource. No sampling, Frame
// synchronization or animation-clock change occurs. Frames remain borrowed
// only until the next resource mutation; root is modelling, never a fresh LTM.
struct ActorPoseView {std::span<const Matrix> frames;Matrix root;};
struct ActorResourceBounds {
    // Original mode0 clump-local and mode1 world values, in that order.
    std::array<ActorLocalBox,2> boxes;
    std::array<std::array<float,4>,2> spheres;
};
// The game owns animation selection, blending and clocks. The renderer consumes
// supplied frame matrices or evaluates an original library pose at a supplied
// time. No platform/library object crosses this boundary.
class ActorRenderer {
public:
    // Actual original named Atomic frame after its parent hierarchy is synchronized.
    virtual std::optional<Matrix> NamedHookWorldMatrix(std::string_view)const {throw std::logic_error("actor renderer: named hook query unavailable");}
    virtual std::optional<Matrix> SceneHandHookMatrix(bool)const {throw std::logic_error("actor renderer: scene hand hook query unavailable");}
    virtual std::unique_ptr<ActorSceneHandAttachment> AttachSceneHand(ActorRenderer&,pal4::BaseObjectState&,std::array<float,3>,std::string_view,bool,SceneHandServices&) {
        throw std::logic_error("actor renderer: scene hand attachment unavailable");
    }
    virtual std::unique_ptr<ActorHandAttachment> AttachCombatHand(ActorRenderer&,std::string_view,std::uint32_t) {
        throw std::logic_error("actor renderer: actual Combat hand attachment unavailable");
    }
    // Non-synchronizing actual source root observation, also for shadow Clumps.
    virtual ActorFrameState BorrowRootFrameState()const{throw std::logic_error("actor source root state unavailable");}
    virtual ~ActorRenderer() = default;
    virtual ActorPoseView BorrowCurrentPose()const {
        throw std::logic_error("actor renderer: current resource pose unavailable");
    }
    // Actual source Atomics/geometry and getLTM, in original visitation order.
    // Unlike BorrowCurrentPose this deliberately synchronizes queried Frames,
    // just as original resource bounds initialization does. No animation step.
    virtual ActorResourceBounds CalculateResourceBounds()const {
        throw std::logic_error("actor renderer: actual resource bounds unavailable");
    }
    virtual ActorLocalBox CalculateResourceBox(std::uint32_t)const {
        throw std::logic_error("actor renderer: actual resource box unavailable");
    }
    virtual std::array<float,4> CalculateResourceSphere(std::uint32_t)const {
        throw std::logic_error("actor renderer: actual resource sphere unavailable");
    }
    // Original ObjectTransform boundary: synchronize the actual source root's
    // LTM deliberately, without advancing its animation or rebuilding a pose.
    virtual ActorMatrixState ResourceRootTransform()const {
        throw std::logic_error("actor renderer: actual resource root unavailable");
    }
    virtual ActorLocalBox ResourceBoxFromPoints(std::span<const std::array<float,3>>)const {
        throw std::logic_error("actor renderer: resource box service unavailable");
    }
    virtual void Build(const Actor& actor) = 0;
    virtual void SetEnvironmentMap(const Texture&,float,bool) {
        throw std::logic_error("actor renderer: environment map is unavailable");
    }
    virtual void SetMaterialColor(std::uint32_t) {
        throw std::logic_error("actor renderer: material color unavailable");
    }
    // Replace the first material of the original FACE-tagged atomic. The
    // texture is decoded by the caller from the actor's original resource path.
    virtual void SetFaceTexture(const Texture&,std::string_view) {
        throw std::logic_error("actor renderer: face texture unavailable");
    }
    virtual void RestoreFaceTexture() { throw std::logic_error("actor renderer: face texture restore unavailable"); }
    virtual void RefreshAlphaBindings() { throw std::logic_error("actor renderer: alpha bindings unavailable"); }
    virtual void SetLegTexture(const Texture&,std::string_view) { throw std::logic_error("actor renderer: leg texture unavailable"); }
    virtual void RestoreLegTexture() { throw std::logic_error("actor renderer: leg texture unavailable"); }
    // One canonical numeric local-to-clump matrix per original actor frame.
    // Invalid replacement must leave the previous pose and GPU state intact.
    virtual void SetFrames(std::span<const Matrix> frames) = 0;
    // Sample an original ANM through the native resource's library, without
    // advancing a game clock. seconds is already bounded to [0,duration].
    // Null restores original bind modelling. Returns the clump-local skin pose.
    // Model changes must follow their real event order relative to this call.
    // Legacy backends explicitly reject this optional original-resource path.
    virtual std::vector<Matrix> SetOriginalPose(const AnimationClip*,float) {
        throw std::logic_error("actor renderer: original animation consumer unavailable");
    }
    // Blend original first poses into an already selected target. The target's
    // animation, key references and time remain intact. The caller owns weight.
    virtual std::vector<Matrix> SetOriginalBlendPose(const AnimationClip&,const AnimationClip&,float) {
        throw std::logic_error("actor renderer: original blend consumer unavailable");
    }
    // Captures this built resource; a subsequent Build creates a different owner.
    // Release the consumer before retiring its device/context.
    virtual ActorPoseConsumer OriginalAnimationConsumer() {
        throw std::logic_error("actor renderer: original animation events unavailable");
    }
    virtual ActorRootConsumer OriginalRootConsumer() {
        throw std::logic_error("actor renderer: original root events unavailable");
    }
    // Idle-frame original-resource checkpoint. Restore builds a candidate and
    // commits only after complete validation. Retire producers/world bindings
    // before replacement; scene/world/global ordering is a separate layer.
    virtual ActorRuntimeState CaptureRuntimeState() const {
        throw std::logic_error("actor renderer: runtime checkpoint unavailable");
    }
    virtual ShadowActorRuntimeState CaptureShadowRuntimeState(const ShadowLight&)const {
        throw std::logic_error("actor renderer: coordinated shadow checkpoint unavailable");
    }
    // Restore into an unbound owner. Returned light belongs to the newly
    // published resource; retire the previous light before replacing its actor.
    virtual std::unique_ptr<ShadowLight> RestoreShadowRuntimeState(const Actor&,const ShadowActorRuntimeState&) {
        throw std::logic_error("actor renderer: coordinated shadow restoration unavailable");
    }
    // Explicit SceneWorldRenderer associations, excluding device upload storage.
    virtual std::size_t WorldBindingCount()const {
        throw std::logic_error("actor renderer: world binding query unavailable");
    }
    virtual void RestoreRuntimeState(const Actor&,const ActorRuntimeState&) {
        throw std::logic_error("actor renderer: runtime restoration unavailable");
    }
    // Game-owned8452 wrapper around the existing lower render chain. Queries
    // consume the same cached state written at actual Atomic submission.
    virtual void SetFrustumCallbacks(bool){throw std::logic_error("actor renderer: frustum callbacks unavailable");}
    virtual bool FrustumCollisionAllowed()const{throw std::logic_error("actor renderer: frustum admission unavailable");}
    virtual std::optional<ClumpCollisionHit> IntersectLine(std::array<float,3>,std::array<float,3>)const{throw std::logic_error("actor renderer: original Clump line query unavailable");}
    virtual std::vector<std::vector<CollisionTriangle>> CollisionTriangles()const{throw std::logic_error("actor renderer: original collision triangles unavailable");}
    // Actual original Clump root modelling, without synchronizing its LTM.
    virtual rw_math::RotationQueryResult QueryRootRotation()const{throw std::logic_error("actor renderer: root rotation query unavailable");}
    // Original runtime LIGHT/MODULATE updates, one value per source geometry.
    // Vertex-layout changes require Build and reject transactionally here.
    virtual void SetGeometryFlags(std::span<const std::uint32_t> flags) = 0;
    virtual void SetInstanceMatrix(const Matrix& instance) = 0;
    // Available only on an explicitly loaded shadow actor borrowing main skin.
    virtual std::unique_ptr<ShadowLight> CreateShadowLight() = 0;
    virtual void Render(std::span<const DrawAppearance> appearance={},
                        const ActorRenderOptions& options={}) = 0;
    virtual const ActorRenderStats& stats() const = 0;
};
}
