#pragma once

#include "core/combat/composition.h"
#include "core/combat/handoff.h"
#include "core/session/render_frame.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>

namespace pal4 {
class ICombatSystemColdRuntime;
class ICombatSystemStartServices;
class ICombatSceneServices;
class ICombatSceneFrameRuntime;
class ICombatSystemFrameRenderer;
class ICombatSceneUpdateServices;
class ICombatConfigurationState;
}

namespace pal4::portable {
struct ChapterHost;
class ChapterCombatConfigurationBinding;
struct ChapterFrame;
struct ChapterRenderRequestView {
    int width, height;
    const Matrix& view_projection;
    const std::function<void(RenderDevice&)>& readback;
};

struct ChapterModalFrame {
    const void* owner{};
    std::function<bool()> visible;
    std::function<void()> close;
    std::function<void(float)> draw;
};

// The XML receives a normalized CombatResult boolean, while the later Scene
// result path reads the raw System +504 value. Keep that raw value by copy;
// never expose the temporary XML document or a process address.
struct ChapterSceneResultSnapshot {
    std::uint32_t result{};
};

// Game-thread observation, scoped to this application instance. Zero sequence
// means no completed Combat -> Scene handoff. Result is the raw System +504:
// 0 defeat, 1 victory, 2 escape/scripted ending. GameOver is not a Scene handoff.
struct ChapterCommittedCombatResult {
    std::uint64_t sequence{};
    std::uint32_t result{};
};

class IChapterSceneResultConsumer {
public:
    virtual ~IChapterSceneResultConsumer() = default;
    virtual void ConsumeCombatResult(const ChapterSceneResultSnapshot&) = 0;
};

// Application-owned PALGameIV state composition around the actual ChapterHost
// frame bodies. Combat is registered immediately and prepared only after a
// complete set of platform services is supplied.
class ChapterApplicationStates final {
public:
    explicit ChapterApplicationStates(ChapterHost&);
    ~ChapterApplicationStates();
    ChapterApplicationStates(const ChapterApplicationStates&) = delete;
    ChapterApplicationStates& operator=(const ChapterApplicationStates&) = delete;

    [[nodiscard]] IChapterCombatHost& CombatHost() noexcept;
    [[nodiscard]] ChapterCombatComposition& CombatComposition() noexcept;
    [[nodiscard]] std::optional<std::uint32_t> CurrentStateId() const;

    // Marks the already-started NewGame script as the active Scene state. It
    // never reloads a scene or replays an initializer.
    bool EnterScene();
    bool OpenModalFrame(ChapterModalFrame);
    [[nodiscard]] bool ModalFrameActive(const void* owner) const noexcept;
    void CloseModalFrame(const void* owner);
    [[nodiscard]] ChapterFrame Update(float elapsed);
    // Complete an End requested after Update/Render have returned, without
    // advancing the Combat system or UI a second time.
    void CompleteCombatFrame();
    // Drain the failure request after Combat dispatch has returned. State 7
    // must already be registered with the application's state registry.
    void TransitionCombatToGameOver();
    void RenderScene(int width, int height, const Matrix& view_projection,
                     const std::function<void(RenderDevice&)>& readback);
    // Borrowed only during RenderScene dispatch; rejects every other call.
    [[nodiscard]] ChapterRenderRequestView ActiveRenderRequest() const;

    // The Combat update owner binds the actual game result recipient. It must
    // outlive this binding. The consumer runs in Scene.Enter after Combat Leave
    // and before the registry publishes Scene as current.
    void BindSceneResultConsumer(IChapterSceneResultConsumer&);
    void UnbindSceneResultConsumer(IChapterSceneResultConsumer&);

    // Called by the Combat update's Transition callback after its result has
    // been copied from the temporary result document. The payload is owned by
    // this application until the drained Scene transition consumes it.
    void DeferSceneResult(ChapterSceneResultSnapshot);
    [[nodiscard]] ChapterCommittedCombatResult LastCombatResult() const noexcept;

    void BindCombatRuntime(std::uint32_t logical_system_owner,
        std::filesystem::path game_data,
        ICombatSystemColdRuntime& cold,
        ICombatSystemStartServices& start,
        ICombatSceneServices& scene,
        ICombatSceneFrameRuntime& frame,
        ICombatSystemFrameRenderer& renderer,
        ICombatSceneUpdateServices& update,
        ICombatStartSessionLifecycle* start_lifecycle = nullptr);

    // Bind the actual platform System configuration tail. It is optional and
    // does not make the registered Combat state ready on its own.
    void BindCombatConfigurationOwner(ICombatConfigurationState&);
    ChapterCombatConfigurationBinding& CombatConfigurationBinding();
    void UnbindCombatConfigurationOwner(ICombatConfigurationState&);
    [[nodiscard]] bool CombatConfigurationOwnerBound() const noexcept;

    void Shutdown();
    // Retire active Combat through its real Leave path before shutdown. A
    // faulted registry uses its explicit fault cleanup and host verifier.
    void LeaveCombatForShutdown();
    [[nodiscard]] bool IsShutdown() const noexcept;

    // PALGameIV transition timestamps are owned by this application state
    // host, independently of the ChapterHost GameClock.
    [[nodiscard]] std::uint32_t StateTimestamp(std::uint32_t offset) const;
    [[nodiscard]] bool StateLabelCleanupPending() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// The public ChapterHost frame entry routes through the registry; the Scene
// state calls this extracted body to avoid recursively re-entering that route.
ChapterFrame AdvanceChapterScene(ChapterHost&, float elapsed);
}
