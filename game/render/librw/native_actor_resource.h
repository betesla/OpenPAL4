#pragma once
#include "core/characters/actor_renderer.h"
#include "actor_root.h"
namespace rw {struct World;struct Matrix;}
namespace pal4::graphics {
// Internal native-stream owner. Only portable numeric/resource data cross this boundary.
class NativeActorResource {
public:
    NativeActorResource(rw::World&,const portable::Actor&,std::shared_ptr<ActorRoot>);
    ~NativeActorResource();
    std::size_t AtomicCount()const;
    std::vector<bool> AlphaQueueBindings()const;
    // Original loaded Frame/object visitation, before render-only skin rewiring.
    std::span<const std::size_t> SpatialOrder()const;
    rw::Frame* SpatialRoot()const;
    rw::Frame* RegisterSpatialRoot();
    rw::Frame* RegisterRestoredSpatialRoot();
    void UnregisterSpatialRoot();
    void MarkSpatialDirty();
    bool SpatiallyRegistered()const;
    std::size_t SpatialRegistrationCount()const;
    portable::ActorNativeState CaptureRuntimeState(rw::Frame* coordinatedLight=nullptr)const;
    std::vector<rw::Frame*> RuntimeFrames()const;
    // Only called on an unpublished candidate resource.
    void RestoreRuntimeState(const portable::ActorNativeState&,rw::Frame* coordinatedLight=nullptr);
    void SetInstanceMatrix(const portable::Matrix&);
    std::vector<portable::Matrix> SetOriginalPose(const portable::AnimationClip*,float);
    std::vector<portable::Matrix> SetOriginalBlendPose(const portable::AnimationClip&,const portable::AnimationClip&,float);
    portable::ActorPoseResult ApplyAnimationEvent(const portable::ActorPoseEvent&);
    rw::Matrix ApplyRootEvent(const portable::ActorRootEvent&);
    portable::Matrix AtomicWorldMatrix(std::size_t)const;
    void AttachCombatHand(NativeActorResource& child,std::string_view hook,std::uint32_t animationId);
    void DetachCombatHand(NativeActorResource& child,std::string_view hook);
    void AttachSceneHand(NativeActorResource&,pal4::BaseObjectState&,std::array<float,3>,std::string_view,bool,portable::SceneHandServices&);
    void DetachSceneHand(NativeActorResource&,pal4::BaseObjectState&,bool,portable::SceneHandServices&);
    portable::Matrix SceneHandEffectMatrix()const;
    portable::Matrix AttachedWorldMatrix()const;
    portable::ActorResourceBounds CalculateResourceBounds()const;
    portable::ActorLocalBox CalculateResourceBox(std::uint32_t mode)const;
    std::array<float,4> CalculateResourceSphere(std::uint32_t mode)const;
    portable::ActorMatrixState ResourceRootTransform()const;
    portable::ActorFrameState BorrowRootFrameState()const;
    std::size_t SetFrames(std::span<const portable::Matrix>);
    // Nonzero only for independent node palettes still owned by one full update.
    std::uint64_t PublishedPose() const noexcept;
    // Frozen draws touch only their actual render node/palette and geometry.
    // Source Frames, other Atomics and game animation remain unchanged.
    std::size_t SetAtomicFrames(std::size_t,std::span<const portable::Matrix>);
    void SetAtomicGeometryFlags(std::size_t,std::span<const std::uint32_t>);
    void SetGeometryFlags(std::span<const std::uint32_t>);
    void SetMaterialColor(std::uint32_t);
    void SetEnvironmentMap(const portable::Texture&,float,bool);
    void SetFaceTexture(const portable::Texture&,std::string_view);
    void RestoreFaceTexture();
    void SetLegTexture(const portable::Texture&,std::string_view);
    void RestoreLegTexture();
    void RefreshAlphaBindings();
    void Render(std::span<const portable::DrawAppearance>);
    bool AtomicDrawable(std::size_t)const;
    std::span<const std::size_t> AtomicDraws(std::size_t)const;
    bool AtomicRenderEnabled(std::size_t)const;
    void SetFrustumCallbacks(bool);
    bool HasFrustumCallbacks()const;
    bool FrustumCollisionAllowed()const;
    std::optional<portable::ClumpCollisionHit> IntersectLine(std::array<float,3>,std::array<float,3>)const;
    std::vector<std::vector<portable::CollisionTriangle>> CollisionTriangles()const;
    portable::rw_math::RotationQueryResult QueryRootRotation()const;
    void DispatchFrustum(std::size_t,const std::function<portable::Matrix()>&,const std::function<void()>&);
    void AppendAtomicAppearance(std::size_t,std::span<const portable::DrawAppearance>,
                                std::vector<portable::DrawAppearance>&)const;
    using PaletteRows=std::vector<std::array<float,4>>;
#ifdef RW_VULKAN
    bool HasPaletteBatch()const noexcept;
    void PreparePalette(std::span<const portable::Matrix>,PaletteRows&)const;
    // Caller has proved that the frozen palette and root are still live.
    // A false return never enters a draw or a user callback.
    bool TrySubmitCurrentSkin(std::size_t,std::span<const portable::DrawAppearance>,
                              std::span<const std::array<float,4>>,std::span<const std::uint32_t> frozenFlags);
#endif
    void RenderAtomic(std::size_t,std::span<const portable::DrawAppearance>,bool compact=false,
                      std::span<const std::array<float,4>> rows={});
private:
    std::size_t PublishFrames(std::span<const portable::Matrix>,std::size_t projected);
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
