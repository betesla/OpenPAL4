#pragma once

#include "core/combat/combat_system_render.h"
#include "core/characters/actor_pose_events.h"
#include "core/characters/actor_root_events.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_world_scene.h"
#include "core/effects/render_backend.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace pal4::portable {

class ICombatWorldSceneRenderOwner {
public:
    virtual ~ICombatWorldSceneRenderOwner() = default;
    // Commit on success only. On failure no reference to the candidate may
    // survive; only a successfully prepared world is paired with ReleaseWorld.
    virtual void PrepareWorld(CombatWorldScene&) = 0;
    virtual void ReleaseWorld(CombatWorldScene&) = 0;
};

// Concrete Combat BSP/environment/actor drawing slice. The frame adapter calls
// RenderFrame so the shared 58AF70/576220 phase order remains authoritative.
// Non-world phases are borrowed from a required platform owner and never
// silently skipped.
class CombatSceneRender final : public ICombatSystemFrameServices,
                                public ICombatWorldModelServices,
                                public ICombatWorldSceneRenderOwner,
                                public pal4::ICombatSystemFrameRenderer {
public:
    using ActiveWorld = std::function<CombatWorldScene*()>;
    using CurrentState = std::function<std::uint32_t()>;
    using CameraEffectApply = std::function<void(RenderDevice&)>;

    CombatSceneRender(RenderBackend&, CombatCameraProvider&,
                      ICombatSystemFrameServices& other_phases,
                      ActiveWorld active_world, CurrentState current_state,
                      CameraEffectApply apply_camera_effect = {});
    ~CombatSceneRender() override;
    CombatSceneRender(const CombatSceneRender&) = delete;
    CombatSceneRender& operator=(const CombatSceneRender&) = delete;

    // Pass this factory to CombatStartOwner/CombatModelPool before creating
    // actors. Both callbacks borrow one actual RenderBackend ActorRenderer and
    // keep it alive for the full pool/cache lifetime.
    [[nodiscard]] CombatActorRenderConsumers CreateActorRenderConsumers(
        const Actor&);
    void InitializeModelFrame(Actor&);
    void ValidateModelDetached(const Actor&) const;
    void ValidateModel(const Actor&) const;
    Matrix SetModelScale(Actor&,std::array<float,3>);
    ActorRenderer& ModelRenderer(Actor&);
    void BindActorActivities(std::function<void(std::uint32_t)>);
    void UnbindActorActivities();
    void BindShadowSettings(std::function<ShadowGroundSettings()>,bool load_shadows=true);
    void UnbindShadowSettings();
    void BeginStageActorUpdate();
    void UpdateActorResource(std::uint32_t actor,float elapsed);
    void UpdateActorResources(float elapsed);
    void UpdateActorBounds(std::uint32_t actor);
    // Shared GameWorldRenderer/RwDictSchema update on the actual combat assets.
    void UpdateWorldParameters(float elapsed);
    using VisitStageActors = std::function<void(const std::function<void(std::uint32_t)>&)>;
    void BindStageActors(VisitStageActors);
    void UnbindStageActors();

    // Explicit pre-frame prepare is useful to resource composition. The first
    // actual model activation also prepares the same scene while the device is
    // idle; preparation during an active draw is rejected.
    void PrepareWorld(CombatWorldScene&) override;
    void ReleaseWorld(CombatWorldScene&) override;

    // Call after CombatCamera update/activation and before RenderDevice::beginFrame.
    // The borrowed effect owner applies its current frame after the base pose.
    // librw rejects camera mutation once BeginFrame has made the camera active.
    void PrepareFrameCamera();
    // Final camera of the current combat world, including the active shot.
    [[nodiscard]] std::optional<RenderCamera> OverlayCamera() const;

    void Render(std::uint32_t frame) override;
    void RenderFrame(std::uint32_t state, std::uint32_t frame);
    [[nodiscard]] std::optional<ClumpCollisionHit> IntersectActorLine(
        std::uint32_t parent, std::array<float, 3> start,
        std::array<float, 3> end) const;
    [[nodiscard]] bool UsesCameraAndWorld(const CombatCameraProvider&,const CombatWorldScene&) const;
    [[nodiscard]] bool HasActiveActor(std::uint32_t parent) const noexcept;

    bool Inactive() override;
    void World(std::uint32_t frame) override;
    void GameObject(std::uint32_t frame) override;
    void Actors(std::uint32_t frame) override;
    void Ui(std::uint32_t frame) override;
    void Console(std::uint32_t frame) override;
    void Debug(std::uint32_t frame) override;

    void Activate(const CombatBoundModelView&, const Scene&) override;
    void Deactivate(const CombatBoundModelView&, const Scene&) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::portable
