#pragma once

#include "core/combat/combat_system_start.h"
#include <memory>

namespace pal4 { class ICombatSystemStartConsoleRuntime; class ICombatSystemUiRuntime; class IAnimationEventQueueActivityRuntime; class NativeScriptEventRouter; }
namespace pal4::portable { class ChapterApplicationStates; class ChapterCombatSystemOwner; class ChapterCombatColdOwner; class CombatCameraProvider; }
namespace pal4::sdl_game {

// The cold owner owns the console image; this owns its actual shared animation
// queue and delegates animation identities to the real activity owner.
class ChapterCombatConsoleQueue final {
public:
    ChapterCombatConsoleQueue(portable::ChapterCombatSystemOwner&,
        portable::ChapterCombatColdOwner&, IAnimationEventQueueActivityRuntime&);
    ~ChapterCombatConsoleQueue();
    ChapterCombatConsoleQueue(const ChapterCombatConsoleQueue&)=delete;
    ChapterCombatConsoleQueue& operator=(const ChapterCombatConsoleQueue&)=delete;
    [[nodiscard]] std::uint32_t Console() const noexcept;
    void Reset();
    void Update(float elapsed);
    std::uint32_t Dispatch(std::uint32_t argument);
    void Add(std::uint32_t animation,bool owned,bool delayed);
    [[nodiscard]] bool ReadyForActivityRebind() const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};

class ChapterCombatStartConsoleServices final : public ICombatSystemStartConsoleRuntime {
public:
    ChapterCombatStartConsoleServices(portable::ChapterCombatSystemOwner&,
        portable::ChapterCombatColdOwner&, ChapterCombatConsoleQueue&,
        portable::CombatCameraProvider&, NativeScriptEventRouter&);
    std::uint8_t ReadByte(std::uint32_t) override;
    std::uint32_t GetConsole() override;
    void ResetConsole(std::uint32_t) override;
    void SetupCameraDefaults() override;
    void UnsubscribeConsoleEvents(std::uint32_t) override;
    void SubscribeConsoleEvents(std::uint32_t) override;
    void DispatchScriptEvent(std::string_view,std::int32_t) override;
private:
    void RequireConsole(std::uint32_t) const;
    portable::ChapterCombatSystemOwner& system_;
    portable::ChapterCombatColdOwner& cold_;
    ChapterCombatConsoleQueue& queue_;
    portable::CombatCameraProvider& camera_;
    NativeScriptEventRouter& router_;
};

// The concrete actor/game-object managers implement these original Start
// operations; this interface must not be bound to success-only placeholders.
class IChapterCombatStartManagers {
public:
    virtual ~IChapterCombatStartManagers() = default;
    virtual void ClearCombatRosters() = 0;
    virtual void InitializeCombatGameManager() = 0;
};

// Downstream of ChapterCombatStartServices and CombatStartOwner. Operations
// owned by those wrappers reject if accidentally dispatched here.
class ChapterCombatHostStartServices final : public ICombatSystemStartServices {
public:
    ChapterCombatHostStartServices(portable::ChapterApplicationStates&,
        portable::ChapterCombatSystemOwner&, ICombatSystemStartConsoleRuntime&,
        ICombatSystemUiRuntime&, IChapterCombatStartManagers&);
    void InitializeRequest(std::uint32_t) override;
    std::int32_t ConfigChildCount(std::uint32_t) override;
    std::optional<std::string> FindAttributeString(std::uint32_t,std::string_view) override;
    std::int32_t GetConfigInt(std::uint32_t,std::string_view,std::int32_t) override;
    bool ColdInitialized() override;
    void InitializeCold() override;
    void ResetCollections() override;
    void ClearRosters() override;
    void ResetConsole() override;
    bool Inactive() override;
    void LoadWorld(std::string_view,std::string_view) override;
    void InitializeGameManager() override;
    void ShowUi() override;
    void CreateMonsters(std::uint32_t,std::int32_t) override;
    void CreatePlayers() override;
    bool HasPlayers() override;
    bool CommitReady(std::int32_t) override;
private:
    portable::ChapterApplicationStates& application_;
    portable::ChapterCombatSystemOwner& system_;
    ICombatSystemStartConsoleRuntime& console_;
    ICombatSystemUiRuntime& ui_;
    IChapterCombatStartManagers& managers_;
};
}
