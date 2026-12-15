#pragma once

#include "scene_platform.h"
#include "ui_services.h"
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_roster.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>

class ChapterUiFrameManager;
class ChapterCombatHints;
namespace pal4 {
class ICombatSystemColdRuntime; class ICombatSystemStartServices;
class ICombatSystemFrameRenderer; class IScriptTaskQueueSequence;
class IScriptTaskQueueRuntime; class NativeScriptEventRouter;
class RandomNumberGenerator; class IAnimationEventQueueActivityRuntime; class ICombatSystemUiRuntime;
}
namespace pal4::portable {
struct ChapterHost; struct OriginalCombatData; class EquipmentInventory;
class ChapterApplicationStates; class ChapterCombatSystemOwner;
class ChapterCombatTimedEvents; class ChapterCombatGameStats;
class ChapterCombatColdOwner; class CombatCameraProvider;
class ChapterCombatRenderPlatform; class CombatStartOwner; class RenderDevice;
class CombatSceneRender;
class CombatPreparePlaybackServices; class CombatFormulaCatalog;
class CombatSkillSystemOwner; class CombatActorStartFactory; class CombatActorEffectOwner; class CombatActorManagerIdentity;class EffectPlayback; class CombatTaskQueue;class CombatPlayerStateEvents;
struct OriginalDatabaseCatalogs;
class ICombatModelLifecycle; class ICombatSchedulingContext;class CombatPlayerHandModels;
class IPlayerCacheActivation;
class ICombatStartInputCallback;
class ICombatStartSpatialListener;
}
namespace pal4::sdl_game {
class ChapterCombatScenePlatform;
class IChapterCombatStartManagers;
class ChapterCombatConsoleQueue;
class ChapterCombatLiveBattle;
class ChapterCombatRenderHooksOwner;
class IChapterCombatStagedServices;
struct ChapterCombatStagedContext;

// The application owns these live dependencies and keeps them through Close.
struct ChapterCombatPlatformInputs {
    portable::ChapterHost& host;
    portable::ChapterApplicationStates& application;
    portable::ChapterCombatSystemOwner& system;
    portable::ChapterCombatRenderPlatform& render;
    ChapterCombatRenderHooksOwner& render_hooks;
    ChapterCombatScenePlatform& scene;
    std::unique_ptr<IChapterCombatUiServices> ui;
    ICombatUiFrameManager& ui_frame;
    portable::ChapterCombatColdOwner& cold;
    portable::CombatCameraProvider& camera;
    ICombatSystemUiRuntime& system_ui;
    IChapterCombatStartManagers& managers;
    portable::ChapterCombatTimedEvents& timed_events;
    portable::ChapterCombatGameStats& stats;
    const portable::OriginalDatabaseCatalogs& database;
    portable::CombatPlayerStateEvents& player_events;
    const portable::OriginalCombatData& original;
    const portable::EquipmentInventory& inventory;
    portable::IPlayerCacheActivation& player_activation;
    portable::ICombatModelLifecycle& model_lifecycle;
    portable::CombatPlayerHandModels& hand_models;
    NativeScriptEventRouter& router;
    portable::ICombatSchedulingContext& scheduling;
    portable::CombatSkillSystemOwner& skill_system;
    portable::EffectPlayback& combat_effects;
    std::function<std::unique_ptr<portable::ICombatStartInputCallback>(portable::CombatStartOwner&)> create_input;
    portable::ICombatStartSpatialListener& listener;
    portable::CombatPreparePlaybackServices& prepare_services;
    portable::CombatActorManagerIdentity& effect_manager;
    const portable::CombatFormulaCatalog& formulas;
    RandomNumberGenerator& random;
    std::uint32_t actor_manager_token;
    std::uint32_t router_token;
    std::uint32_t arena_token;
    std::uint32_t camera_token;
    std::function<std::unique_ptr<IChapterCombatStagedServices>(ChapterCombatStagedContext)> create_staged;
};

// Owns the real Start/Ready/prepare/AoE chain. All required host providers
// must already be live; this object does not synthesize readiness or phases.
class ChapterCombatPlatform final {
public:
    explicit ChapterCombatPlatform(ChapterCombatPlatformInputs);
    ~ChapterCombatPlatform();
    ChapterCombatPlatform(const ChapterCombatPlatform&) = delete;
    ChapterCombatPlatform& operator=(const ChapterCombatPlatform&) = delete;

    portable::CombatStartOwner& Start() noexcept;
    portable::CombatActorStartFactory& ActorStart() noexcept;
    portable::CombatActorEffectOwner& ActorEffects() noexcept;
    portable::CombatTaskQueue& Tasks() noexcept;
    ChapterCombatConsoleQueue& ConsoleAnimations() noexcept;
    void BindConsoleActivity(IAnimationEventQueueActivityRuntime&);
    void UnbindConsoleActivity(IAnimationEventQueueActivityRuntime&);
    ::ChapterUiFrameManager& UiFrame();
    ::ChapterCombatHints& Hints();
    portable::ChapterCombatTimedEvents& TimedEvents() noexcept;
    ChapterCombatLiveBattle* LiveBattle() noexcept;
    void DispatchConsoleVisual(std::uint32_t callback,std::uint32_t payload);
    portable::CombatSceneRender& SceneRenderer() noexcept;
    void SetElapsed(float);
    void BindStagedConsumers(std::function<void(ChapterCombatLiveBattle&)>,std::function<void()> rollback,
                             std::function<void()> cleanup_game_object);
    void UnbindStagedConsumers();
    void RetireGameplayUi();
    void RetireBattle();
    // Retire an interrupted or faulted battle before the Combat state is left.
    void CleanupInterruptedBattle();
    // Call only after the application has left Combat and shut down its state
    // owner; the application and every supplied dependency must still exist.
    void Close();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
