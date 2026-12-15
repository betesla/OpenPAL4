#pragma once

#include "core/combat/combat_system_render.h"
#include "core/combat/combat_system_update.h"
#include "core/combat/combat_frame_owner.h"
#include "core/combat/combat_scene_render.h"
#include "core/combat/combat_scene_frame_runtime.h"
#include "core/combat/combat_scene_update_owner.h"
#include "core/combat/combat_start_owner.h"

#include <functional>
#include <memory>

namespace pal4::portable {

class CombatSceneUpdateOwner;
class CombatSceneUpdateHost;
class EffectPlayback;
class CombatActorEffectOwner;

// Required application-owned work around the concrete Combat world/actor and
// timed-effect owners. Every callback must dispatch to a live game/UI owner.
struct ChapterCombatRenderHooks {
    std::function<float()> elapsed;
    std::function<float()> frame_scale;
    std::function<void(RenderDevice&)> apply_camera_effect;
    std::function<void(std::uint32_t)> render_game_objects;
    std::function<void(std::uint32_t)> render_ui;
    std::function<void(std::uint32_t)> render_console;
    std::function<void(std::uint32_t)> render_debug;
    std::function<void()> sync_effect_attachments;
    std::function<void(float)> update_timed_events;
    std::function<void(float)> update_actor_data;
    std::function<void(float)> dispatch_system_update;
    std::function<void(float)> update_console_animation;
    std::function<void(float)> update_world_and_input;
    std::function<void(float)> update_game_objects;
    std::function<void(std::uint32_t)> close_combat_ui;
    std::function<void(std::uint32_t)> end_combat;

    std::function<std::uint32_t()> random_number;
    std::function<std::uint32_t(std::uint32_t)> create_quick_end_iterator;
    std::function<std::int32_t(std::uint32_t)> candidate_count;
    std::function<std::uint32_t(std::uint32_t)> candidate_actor;
    std::function<void(std::uint32_t)> run_candidate_action;
    std::function<void(std::uint32_t, std::uint32_t)> release_candidate;
    std::function<void(std::string_view, std::uint32_t)> dispatch_script_event;
};

void ValidateChapterCombatRenderHooks(const ChapterCombatRenderHooks&);

// Application adapter for the existing Combat render/update algorithms.
// CombatStartOwner owns the active scene and actors; CombatRuntimeOwner owns
// the CombatWorldResources::Lease. This object borrows both and must be
// outlive the Start owner and be destroyed before the RenderBackend.
class ChapterCombatRenderPlatform final : public ICombatSystemFrameServices,
                                          public ICombatSystemFrameUpdateServices {
public:
    ChapterCombatRenderPlatform(
        RenderBackend&, CombatCameraProvider&, CombatSystemFrameState&,
        EffectPlayback&, ChapterCombatRenderHooks, std::uint32_t system_token,
        std::uint32_t quick_end_seed, ICombatSceneFrameWordSource&,
        ICombatArenaFrameProcessor&, ICombatSceneUpdateHost&);
    ~ChapterCombatRenderPlatform() override;
    ChapterCombatRenderPlatform(const ChapterCombatRenderPlatform&) = delete;
    ChapterCombatRenderPlatform& operator=(const ChapterCombatRenderPlatform&) = delete;

    [[nodiscard]] CombatSceneRender& SceneRenderer() noexcept;
    [[nodiscard]] CombatRenderFrameOwner& FrameRenderer() noexcept;
    [[nodiscard]] ICombatSystemFrameUpdateServices& UpdateServices() noexcept;
    [[nodiscard]] CombatSceneUpdateOwner& SceneUpdate() noexcept;
    [[nodiscard]] CombatSceneFrameRuntime& SceneFrame() noexcept;

    // Construct Start using SceneRenderer() and its actor-consumer factory,
    // then bind it before entry. Unbind only after its world has retired.
    void BindStart(CombatStartOwner&);
    void UnbindStart(CombatStartOwner&);
    [[nodiscard]] bool UsesEffects(const EffectPlayback& effects) const noexcept { return &effects_==&effects; }
    void BindActorEffects(CombatActorEffectOwner&);
    void UnbindActorEffects(CombatActorEffectOwner&);

    bool Inactive() override;
    void World(std::uint32_t frame) override;
    void GameObject(std::uint32_t frame) override;
    void Actors(std::uint32_t frame) override;
    void Ui(std::uint32_t frame) override;
    void Console(std::uint32_t frame) override;
    void Debug(std::uint32_t frame) override;

    float FrameScale() const override;
    std::uint32_t RandomNumber() override;
    std::uint32_t CreateQuickEndIterator(std::uint32_t bucket) override;
    std::int32_t GetCandidateCount(std::uint32_t iterator) override;
    std::uint32_t GetCandidateActor(std::uint32_t iterator) override;
    void RunCandidateAction(std::uint32_t actor) override;
    void ReleaseCandidate(std::uint32_t iterator, std::uint32_t flag) override;
    void DispatchScriptEvent(std::string_view name, std::uint32_t payload) override;
    void UpdateTimedEffects(float delta) override;
    void UpdateActorData(float delta) override;
    void DispatchSystemUpdate(float delta) override;
    void UpdateConsoleAnimation(float delta) override;
    void UpdateWorldAndInput(float delta) override;
    void UpdateGameObject(float delta) override;
    void CloseCombatUi(std::uint32_t object) override;
    void EndCombat(std::uint32_t object) override;

private:
    CombatSystemFrameState& state_;
    EffectPlayback& effects_;
    ChapterCombatRenderHooks hooks_;
    CombatStartOwner* start_{};
    CombatActorEffectOwner* actor_effects_{};
    std::unique_ptr<CombatSceneRender> scene_;
    std::unique_ptr<CombatRenderFrameOwner> frame_;
    std::unique_ptr<CombatSceneUpdateOwner> update_;
    std::unique_ptr<CombatSceneFrameRuntime> outer_frame_;
};

} // namespace pal4::portable
