#pragma once

#include "core/session/state_registry.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace pal4 {
class ICombatSystemColdRuntime;
class ICombatSystemStartServices;
class ICombatSceneServices;
class ICombatSceneFrameRuntime;
class ICombatSystemFrameRenderer;
class ICombatSceneUpdateServices;
}

namespace pal4::portable {
class ChapterCombatHandoff;
class ChapterCombatRuntime;
class ChapterCombatScripts;
class CombatRuntimeOwner;
class ICombatStartSessionLifecycle;

// Owns the registration and request/runtime ordering for one chapter session.
// Every platform service and the initial scene state are borrowed real owners.
class ChapterCombatComposition final {
public:
    using ResolveArenaPath = std::function<std::string(std::string_view)>;
    using SetCombatProperty110 = std::function<void(std::uint32_t)>;

    ChapterCombatComposition(
        IChapterStateHost& state_host,
        std::shared_ptr<IChapterState> initial_state,
        ResolveArenaPath resolve_arena_path,
        SetCombatProperty110 set_combat_property_110);
    ~ChapterCombatComposition();

    ChapterCombatComposition(const ChapterCombatComposition&) = delete;
    ChapterCombatComposition& operator=(const ChapterCombatComposition&) = delete;

    [[nodiscard]] ChapterStateRegistry& States() noexcept;
    [[nodiscard]] CombatStateOwnerGeneration CombatGeneration() const noexcept;
    [[nodiscard]] ChapterCombatState& CombatState() noexcept;
    [[nodiscard]] ChapterCombatRuntime& Requests() noexcept;
    [[nodiscard]] ChapterCombatHandoff& Handoff() noexcept;
    [[nodiscard]] CombatRuntimeOwner& Combat();

    // Bind only when every real Combat provider is ready. The registered state
    // and request host already exist, but cannot enter Combat before this call.
    void BindRuntime(std::uint32_t logical_system_owner,
        std::filesystem::path game_data,
        ICombatSystemColdRuntime& cold,
        ICombatSystemStartServices& start,
        ICombatSceneServices& scene,
        ICombatSceneFrameRuntime& frame,
        ICombatSystemFrameRenderer& renderer,
        ICombatSceneUpdateServices& update,
        ICombatStartSessionLifecycle* start_lifecycle = nullptr);
    [[nodiscard]] bool IsRuntimeBound() const noexcept;

    void BindScripts(ChapterCombatScripts&);
    void UnbindScripts(ChapterCombatScripts&);

    // Call after the application has left Combat and stopped all dispatch.
    // This removes the registry owner before retiring its readiness verifier.
    void Shutdown();
    [[nodiscard]] bool IsShutdown() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
