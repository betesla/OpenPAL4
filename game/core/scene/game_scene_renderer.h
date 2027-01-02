#pragma once
#include "core/effects/effect_render_state.h"
#include "core/effects/render_backend.h"
#include "core/scene/arena.h"
#include "core/scene/scene_object_resource.h"
#include "core/scene/scene_npc_resource.h"
#include "core/characters/player_graphics_resume.h"
#include "core/scene/scene_pass.h"
#include "core/session/tree_shadow_pass.h"
#include "core/effects/shadow_projection.h"
#include "core/effects/world_uv_animation.h"
#include "core/base/fog_config.h"
#include <memory>

namespace pal4::portable {
class ArenaSource;
class PlayerRoster;
class SceneNpcs;
class SceneObjects;
class MonsterGraphicsResume;
class EffectPlayback;
class EffectTextures;
class ParticleRandom;
struct PlayerSlot;
struct EquipmentInstance;
enum class NpcShadowResources { load_original, omit_for_actor_checkpoint_diagnostic, omit_disabled_by_user };
enum class ChapterShadowMode { original, disabled };
class EnvironmentDistanceState;
enum class ChapterSubmissionKind { world,environment,actor,player };
using ChapterSubmissionObserver=std::function<void(ChapterSubmissionKind,std::size_t,const SceneSubmission&)>;
// In-memory object/world handoff, not a savegame or whole-device checkpoint.
// Contains original CPU assets and shared CPU material history, no GPU owners.
class ChapterObjectRuntimeState {
public:
    ChapterObjectRuntimeState()=default;
private:
    friend class ChapterSceneRenderer;
    friend class ChapterRuntimeState;
    struct Data;
    std::shared_ptr<const Data> data_;
};
// Resource domain owned by ChapterSceneRenderer: object/world state, all four
// internal player slots, effect render resources, and global Frame/camera state.
// CPU gameplay/playbacks remain with their existing owners. External actors
// require their own actor checkpoint and must be supplied in the same order.
class ChapterRuntimeState {
public:
    ChapterRuntimeState()=default;
    const RenderFrameRuntimeState& FrameState()const;
    const ActorRuntimeState& PlayerState(std::size_t slot)const;
    const ActorRuntimeState& ArenaActorState(std::size_t index)const;
    std::size_t PlayerCount()const;
    std::size_t EffectResourceCount()const;
private:
    friend class ChapterSceneRenderer;
    struct Data;std::shared_ptr<const Data> data_;
};
// Scene resources shared by real chapter consumers. No game clocks, action
// selection, visibility or animation simulation live in this renderer.
class ChapterSceneRenderer {
public:
    explicit ChapterSceneRenderer(RenderBackend&,ChapterShadowMode=ChapterShadowMode::original);
    ~ChapterSceneRenderer();
    ChapterSceneRenderer(const ChapterSceneRenderer&)=delete;
    ChapterSceneRenderer& operator=(const ChapterSceneRenderer&)=delete;
    void LoadArena(const ArenaResources&,ArenaSource&,EnvironmentDistanceState* distance=nullptr);
    // Explicit frozen-time image fixtures only. Production uses its CPU owner.
    void LoadArenaForDiagnostics(const ArenaResources&,ArenaSource&,EnvironmentDistanceState* distance=nullptr);
    // Upload a second BSP with the same draw/material layout for an A/B preview.
    // Reuses the original world appearance, environment layers and actors.
    void PrepareAlternateWorldForDiagnostics(const Scene&);
    void SelectAlternateWorldForDiagnostics(bool enabled);
    void BindUvSource(WorldUvAppearanceProvider);
    void BindPlayer(std::size_t,const Actor&);
    void BindPlayerResource(std::uint32_t,PlayerRoster&,ArenaSource&);
    void RetireDetachedPlayer(std::uint32_t);
    void PrepareBoundPlayer(std::size_t);
    // The explicit character pass consumes this scene's geometry queue binding.
    void SetPlayerSceneGeometry(std::size_t,bool);
    bool PlayerSceneGeometryRegistered(std::size_t)const;
    // Real PlayerActions obtains this before its first Select. Native pose
    // resources follow their CPU player across arena loads on this device.
    ActorPoseConsumer PlayerAnimationConsumer(std::size_t,const Actor&);
    // Actual arena NPC resource; consumer is bound before initial Select.
    ActorPoseConsumer NpcAnimationConsumer(std::size_t arena_actor,const Actor&);
    NpcSceneResourceFactory NpcResourceFactory(NpcShadowResources=NpcShadowResources::load_original);
    // The NPC owner keeps source alive and releases the returned binding before unregistering.
    std::shared_ptr<SceneObjectResource> RegisterScriptNpc(std::size_t npc_index,const SceneNpcState&,const Actor&,ArenaSource&);
    void UnregisterScriptNpc(std::size_t arena_actor);
    NpcSceneResourceRestoreFactory NpcResourceRestoreFactory();
    NpcSceneCompleteResourceRestoreFactory NpcCompleteResourceRestoreFactory();
    // Prepare and validate all actual NPC candidates, restore the complete
    // global Frame domain, then publish CPU producers without further failure.
    void ResumeNpcGraphicsWithShadows(SceneNpcs&,const RenderFrameRuntimeState&);
    void PrepareAnimatedNpc(std::size_t arena_actor,const Matrix&);
    std::uint32_t DrawAnimatedNpc(std::size_t arena_actor,std::span<const DrawAppearance> appearance={},ActorAtomicAppearance={});
    // Bound native Clump/root, resource mode1: original explicit character
    // phase, without draw-time root/palette overrides or world double submit.
    std::uint32_t DrawPreparedNpc(std::size_t arena_actor);
    void PrepareAnimatedPlayer(std::size_t,const Matrix&);
    std::uint32_t DrawAnimatedPlayer(std::size_t,std::span<const DrawAppearance> appearance={},ActorAtomicAppearance={});
    ActorRenderer& AttachmentPlayerRenderer(std::size_t);
    void SetPlayerWeaponVisuals(std::size_t,std::shared_ptr<ArenaSource>,const PlayerSlot&,
        std::span<const EquipmentInstance>,EffectTextures*,
        std::function<std::optional<std::vector<std::uint8_t>>(std::string_view)>,ParticleRandom* = nullptr);
    void ClearPlayerWeaponVisuals(std::size_t);
    void AdvancePlayerWeaponVisuals(float);
    ActorRenderer& AttachmentGobRenderer(std::size_t);
    // Submit the already sampled pose without replaying character events or
    // changing the main geometry queue. For a bounded presentation inset only.
    void DrawInsetActor(bool player,std::size_t index);
    void DrawAttachment(std::size_t arena_actor);
    void Clear();
    // Factory is scoped to the currently loaded scene and expires on Clear/load.
    // Actual game owners borrow animation/root consumers before first Select.
    SceneObjectResourceFactory ObjectResourceFactory();
    // Capture before SceneObjects::SuspendGraphics; then Clear/destroy this
    // renderer before retiring its device. Restore into an empty renderer.
    // Players/effects are deliberately rejected until their owners and global
    // Frame order are coordinated. Does not pause host simulation or audio.
    ChapterObjectRuntimeState CaptureObjectRuntimeState()const;
    void RestoreObjectRuntimeState(const ChapterObjectRuntimeState&);
    SceneObjectResourceRestoreFactory ObjectResourceRestoreFactory();
    // Capture at an idle current device before retiring any game borrowers.
    // Restore all resources and Frame caches transactionally into an empty
    // renderer, then resume the unchanged CPU producers with the resume factory.
    // Does not pause simulation/audio or handle an already-lost native context.
    ChapterRuntimeState CaptureRuntimeState(std::span<ActorRenderer* const> external={})const;
    void RestoreRuntimeState(const ChapterRuntimeState&,std::span<ActorRenderer* const> external={});
    // Explicit complete canonical-player scope. Recreate the resource domain
    // first, resume other producers, then prepare players and restore Frames.
    ChapterRuntimeState CaptureRuntimeStateWithShadows(std::span<ActorRenderer* const> external={})const;
    void RestoreResourceRuntimeState(const ChapterRuntimeState&,std::span<ActorRenderer* const> external={});
    PlayerResourceRestoreFactory PlayerCompleteResourceRestoreFactory();
    void ResumePlayerGraphicsWithShadows(PlayerActions&,const RenderFrameRuntimeState&);
    // All object/NPC/player candidates remain frozen until the complete Frame
    // layer validates. These three CPU domains then commit without callbacks.
    void ResumeSceneGraphicsWithShadows(SceneObjects&,SceneNpcs&,PlayerActions&,const RenderFrameRuntimeState&,MonsterGraphicsResume* monsters=nullptr);
    // Global Frame/camera layer. Supply every independent external actor in a
    // stable order (e.g. the player). Capture before retirement; restore after
    // all actor/world states and before resuming producers. No platform types.
    RenderFrameRuntimeState CaptureFrameRuntimeState(std::span<ActorRenderer* const> external={})const;
    // Explicit complete shadow inventory. Component/world restoration and CPU
    // producer coordination must be supplied by the owning chapter boundary.
    RenderFrameRuntimeState CaptureFrameRuntimeStateWithShadows(std::span<ActorRenderer* const> external={})const;
    void RestoreFrameRuntimeStateWithShadows(const RenderFrameRuntimeState&,std::span<ActorRenderer* const> external={});
    void RestoreFrameRuntimeState(const RenderFrameRuntimeState&,std::span<ActorRenderer* const> external={});
    bool ObjectResourceBound(std::size_t arena_actor)const;
    std::uint32_t PrepareObject(std::size_t arena_actor,bool visible,std::span<const DrawAppearance> appearance={},ActorAtomicAppearance={});
    // Callback-driven world counts are available after the world pass; before
    // submission no distance/material callback is executed just to count.
    std::uint32_t PreparedObjectTriangles(std::size_t arena_actor)const;
    void SynchronizeWorldObjects();
    // The game supplies a stable original object identity and retains its CPU
    // source. These actors participate in the world and device checkpoints.
    void AddDynamicWorldActor(std::uint32_t identity,const Actor&,const Matrix&);
    void SetDynamicWorldActorTransform(std::uint32_t identity,const Matrix&);
    void SetDynamicWorldActorColour(std::uint32_t identity,std::uint32_t colour);
    ActorPoseConsumer DynamicWorldActorAnimationConsumer(std::uint32_t identity);
    void RemoveDynamicWorldActor(std::uint32_t identity);
    bool HasDynamicWorldActor(std::uint32_t identity) const noexcept;
    // Counts only dynamic identities still registered with the live world.
    std::size_t DynamicWorldActorCount() const;
    // Actor resource indices below identify arena actors, not recyclable slots.
    std::vector<SceneWorldAssociation> WorldAssociations()const;
    void SetSubmissionObserver(ChapterSubmissionObserver);
    // Diagnostic override for the world BSP; normally uses original clockwise culling.
    void SetDiagnosticWorldCulling(SceneCulling);
    // Borrow only while this frame is active; callbacks freeze their own owners.
    SceneRenderQueue& FrameQueue(SceneQueueRole);
    void BeginFrame(const RenderCamera&,float environment_seconds,IEffectCameraObjectRenderFactory* camera_effects=nullptr);
    void DrawWorld();
    // Generate a real player silhouette into an owned runtime mask while the
    // device is idle. The supplied pose/root are copied into a private renderer.
    void UpdatePlayerShadow(std::size_t slot,std::span<const Matrix> frames,const Matrix& model,
                            const std::array<float,3>& sun_direction,float strength=0.55f);
    // Project updated masks onto actual BSP ground triangles in the active frame.
    ShadowProjectionStats DrawCharacterShadows();
    void SetTreeShadowsEnabled(bool);
    void UpdateTreeShadows(const std::array<float,3>& sun_direction,float strength=0.55f,unsigned refresh_budget=1,
                           const std::array<float,3>& focus_position={});
    ShadowProjectionStats DrawTreeShadows();
    ChapterTreeShadowStats TreeShadowStats()const;
    // Retire device-bound preview masks before global Frame capture/restore.
    void InvalidateTreeShadows();
    RenderTexturePixels CapturePlayerShadowMask(std::size_t slot) const;
    // Disposable preview owners are retired before global Frame checkpoints.
    void InvalidateCharacterShadows();
    // Shared original sky/sequence/water and distinct268/300/284 queues,
    // after characters and before effects/UI. Present sequence.xml requires
    // its resource loader; validated absence uses the original disabled branch.
    void DrawScenePass();
    // Replay just the visible BSP in the current camera/target after the normal scene pass.
    void ReplayWorldForDiagnostics();
    const std::optional<pal4::FogConfigState>& SceneFogConfig()const;
    void ApplySceneRenderState();
    void ClearSceneRenderState();
    std::uint32_t DrawActor(std::size_t arena_actor,std::span<const Matrix>,const Matrix&,
                            std::span<const DrawAppearance> appearance={},ActorAtomicAppearance={});
    std::uint32_t DrawPlayer(std::size_t,std::span<const Matrix>,const Matrix&,
                             std::span<const DrawAppearance> appearance={},ActorAtomicAppearance={});
    std::uint32_t DrawEffects(const EffectPlayback&,const Matrix& view_projection,
                              const std::array<float,3>& camera,EffectParticleLook look={});
    void EndFrame();
    const SceneRenderStats& WorldStats() const;
    // Current renderer-lifetime work counters; read only, never samples a pose.
    const ActorRenderStats& PlayerStats(std::size_t slot) const;
    const ActorRenderStats& ActorStats(std::size_t arena_actor) const;
    std::size_t ActorCount() const;
    // Shared resource factory; no native device/window/API escapes to callers.
    RenderBackend& Backend();
    bool ShadowsEnabled() const noexcept;
private:
    void LoadArenaImpl(const ArenaResources&,ArenaSource&,EnvironmentDistanceState*,bool diagnostic);
    ChapterObjectRuntimeState CaptureObjectResources()const;
    ChapterRuntimeState CaptureRuntimeStateImpl(std::span<ActorRenderer* const>,bool)const;
    void RestoreRuntimeStateImpl(const ChapterRuntimeState&,std::span<ActorRenderer* const>,bool);
    std::function<ActorPoseConsumer(std::uint32_t,const Actor&)> RestoredPlayerPoseFactory();
    RenderFrameRuntimeState CaptureFrameRuntimeStateImpl(std::span<ActorRenderer* const>,bool)const;
    void RestoreFrameRuntimeStateImpl(const RenderFrameRuntimeState&,std::span<ActorRenderer* const>,bool);
    struct Impl;std::shared_ptr<Impl> impl_;
};
}
