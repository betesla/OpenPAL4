#pragma once
#include "core/characters/actor_renderer.h"
#include <memory>
#include <optional>

namespace rw { struct World;struct Frame; }
namespace pal4::graphics {
struct SpatialAtomic;
class LibrwSceneWorldRenderer;
// Device composition only; game code consumes portable::ActorRenderer.
// Original DFF resources use the native indexed Clump/Skin/HAnim owner.
// Legacy transports/synthetic actors use the expanded bridge. Shared animation
// poses update matrices; platform handles remain inside this backend.
class LibrwActorRenderer final : public portable::ActorRenderer {
public:
    explicit LibrwActorRenderer(rw::World& world);
    ~LibrwActorRenderer() override;
    LibrwActorRenderer(const LibrwActorRenderer&) = delete;
    LibrwActorRenderer& operator=(const LibrwActorRenderer&) = delete;
    void Build(const portable::Actor&) override;
    std::optional<portable::Matrix> SceneHandHookMatrix(bool)const override;
    std::optional<portable::Matrix> NamedHookWorldMatrix(std::string_view)const override;
    void SetMaterialColor(std::uint32_t) override;
    void SetEnvironmentMap(const portable::Texture&,float,bool) override;
    void SetFaceTexture(const portable::Texture&,std::string_view) override;
    void RestoreFaceTexture() override;
    void SetLegTexture(const portable::Texture&,std::string_view) override;
    void RestoreLegTexture() override;
    void RefreshAlphaBindings() override;
    portable::ActorPoseView BorrowCurrentPose()const override;
    std::unique_ptr<portable::ActorHandAttachment> AttachCombatHand(portable::ActorRenderer&,std::string_view,std::uint32_t) override;
    std::unique_ptr<portable::ActorSceneHandAttachment> AttachSceneHand(portable::ActorRenderer&,pal4::BaseObjectState&,std::array<float,3>,std::string_view,bool,portable::SceneHandServices&) override;
    portable::ActorFrameState BorrowRootFrameState()const override;
    portable::ActorResourceBounds CalculateResourceBounds()const override;
    portable::ActorLocalBox CalculateResourceBox(std::uint32_t)const override;
    std::array<float,4> CalculateResourceSphere(std::uint32_t)const override;
    portable::ActorMatrixState ResourceRootTransform()const override;
    portable::ActorLocalBox ResourceBoxFromPoints(std::span<const std::array<float,3>>)const override;
    void SetFrames(std::span<const portable::Matrix>) override;
    std::vector<portable::Matrix> SetOriginalPose(const portable::AnimationClip*,float) override;
    std::vector<portable::Matrix> SetOriginalBlendPose(const portable::AnimationClip&,const portable::AnimationClip&,float) override;
    portable::ActorPoseConsumer OriginalAnimationConsumer() override;
    portable::ActorRootConsumer OriginalRootConsumer() override;
    portable::ActorRuntimeState CaptureRuntimeState() const override;
    portable::ShadowActorRuntimeState CaptureShadowRuntimeState(const portable::ShadowLight&)const override;
    std::unique_ptr<portable::ShadowLight> RestoreShadowRuntimeState(const portable::Actor&,const portable::ShadowActorRuntimeState&)override;
    std::size_t WorldBindingCount()const override;
    void RestoreRuntimeState(const portable::Actor&,const portable::ActorRuntimeState&) override;
    void SetFrustumCallbacks(bool)override;
    bool FrustumCollisionAllowed()const override;
    std::optional<portable::ClumpCollisionHit> IntersectLine(std::array<float,3>,std::array<float,3>)const override;
    std::vector<std::vector<portable::CollisionTriangle>> CollisionTriangles()const override;
    portable::rw_math::RotationQueryResult QueryRootRotation()const override;
    void SetGeometryFlags(std::span<const std::uint32_t>) override;
    void SetInstanceMatrix(const portable::Matrix&) override;
    std::unique_ptr<portable::ShadowLight> CreateShadowLight() override;
    void Render(std::span<const portable::DrawAppearance> appearance={},
                const portable::ActorRenderOptions& options={}) override;
    const portable::ActorRenderStats& stats() const override;
    // Diagnostic convenience methods retain the existing shared sampler. Real
    // playback consumers submit SampleFrames results through the interface.
    void SetPose(const portable::AnimationClip*,float,
                 portable::AnimationTimeMode=portable::AnimationTimeMode::loop);
    void SetBlendFirstPoses(const portable::AnimationClip&,const portable::AnimationClip&,float);
    void SetInstance(std::array<float,3>,float yawDegrees);
    void SetInstance(std::array<float,3>,std::array<float,3> rotationDegrees);
    // Diagnostic pose/material input. Native geometry lives on the Clump,
    // not in the diagnostic copy's expanded triangle arrays.
    const portable::Actor& source() const;
    const std::vector<portable::Matrix>& sampledFrames() const;
    std::array<rw::Frame*,2> RuntimeRoots()const;
    std::vector<rw::Frame*> RuntimeFrames()const;
    std::vector<rw::Frame*> RuntimeShadowFrames(const portable::ShadowLight&)const;
private:
    portable::ActorRuntimeState CaptureResourceState(rw::Frame* coordinatedLight)const;
    std::unique_ptr<portable::ShadowLight> RestoreResourceState(const portable::Actor&,const portable::ActorRuntimeState&,const portable::ShadowLightRuntimeState*);
    friend class LibrwSceneWorldRenderer;
    struct Impl;
    struct Pose;
    explicit LibrwActorRenderer(std::shared_ptr<Impl>);
    rw::Frame* SpatialRoot()const;
    rw::Frame* RegisterSpatialRoot();
    rw::Frame* RegisterRestoredSpatialRoot();
    bool SpatiallyRegistered()const;
    rw::Frame* RenderRoot()const;
    void UnregisterSpatialRoot();
    std::vector<SpatialAtomic> SpatialAtomics()const;
    std::span<const std::size_t> SpatialOrder()const;
    std::uint64_t SpatialRevision()const;
    bool OwnsWorld(const rw::World&)const;
    void ValidateFrame(std::span<const portable::DrawAppearance>)const;
    void RenderSubset(std::span<const portable::DrawAppearance>,const portable::ActorRenderOptions&,std::optional<std::size_t>);
    std::shared_ptr<Impl> impl_;
    // A queued Pose can own Impl. Keep this one idle slot on the wrapper,
    // never on Impl itself, or the last deferred draw would create a cycle.
    std::shared_ptr<Pose> poseSlot_;
};
std::unique_ptr<portable::ActorRenderer> CreateLibrwActorRenderer(rw::World& world);
}
