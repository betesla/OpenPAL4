#pragma once

#include "core/combat/combat_system_start.h"
#include <cstdint>

namespace pal4 {
class ICombatSystemColdRuntime;
class IScriptTaskQueueRuntime;
class IScriptTaskQueueSequence;
}
namespace pal4::portable {
class ChapterCombatSystemOwner;
class ChapterCombatTimedEvents;
class ChapterCombatGameStats;
class CombatSystemManagerEvents;
class CombatTaskQueue;

class ChapterCombatStartTaskBinding final {
public:
    void Bind(CombatTaskQueue&);
    void Unbind(CombatTaskQueue&);
    void ResetAndClear();
    bool Bound() const noexcept {return queue_!=nullptr;}
private:CombatTaskQueue* queue_{};
};

// Executes the first part of 5756D0 against the actual ActorManager task
// sequence. All borrowed owners must remain alive for every call.
class ChapterCombatStartPreparation final {
public:
    ChapterCombatStartPreparation(ChapterCombatSystemOwner&, ICombatSystemColdRuntime&,
        IScriptTaskQueueSequence&, IScriptTaskQueueRuntime&);
    ChapterCombatStartPreparation(ChapterCombatSystemOwner&, ICombatSystemColdRuntime&,
        ChapterCombatStartTaskBinding&);
    void InitializeRequest(std::uint32_t mode);
    [[nodiscard]] bool ColdInitialized() const;
    [[nodiscard]] bool Inactive() const;
private:
    ChapterCombatSystemOwner& system_;
    ICombatSystemColdRuntime& cold_;
    IScriptTaskQueueSequence* tasks_{};
    IScriptTaskQueueRuntime* task_runtime_{};
    ChapterCombatStartTaskBinding* task_binding_{};
};

// Compose below CombatStartReadyOwner and CombatStartOwner. Bind the latter's
// early manager after construction, before exposing the resulting services.
// Remaining operations are delegated to the actual application platform.
class ChapterCombatStartServices final : public ICombatSystemStartServices {
public:
    ChapterCombatStartServices(ChapterCombatSystemOwner&, ICombatSystemColdRuntime&,
        IScriptTaskQueueSequence&, IScriptTaskQueueRuntime&,
        ChapterCombatTimedEvents&, ChapterCombatGameStats&, ICombatSystemStartServices&);
    ChapterCombatStartServices(ChapterCombatSystemOwner&, ICombatSystemColdRuntime&,
        ChapterCombatStartTaskBinding&,ChapterCombatTimedEvents&,ChapterCombatGameStats&,ICombatSystemStartServices&);
    void BindManager(CombatSystemManagerEvents&);
    void UnbindManager(CombatSystemManagerEvents&);
    [[nodiscard]] bool CollectionsBound() const;
    void InitializeRequest(std::uint32_t) override;
    std::int32_t ConfigChildCount(std::uint32_t) override;
    std::optional<std::string> FindAttributeString(std::uint32_t, std::string_view) override;
    std::int32_t GetConfigInt(std::uint32_t, std::string_view, std::int32_t) override;
    bool ColdInitialized() override;
    void InitializeCold() override;
    void ResetCollections() override;
    void ClearRosters() override;
    void ResetConsole() override;
    bool Inactive() override;
    void LoadWorld(std::string_view, std::string_view) override;
    void InitializeGameManager() override;
    void ShowUi() override;
    void CreateMonsters(std::uint32_t,std::int32_t) override;
    void CreatePlayers() override;
    bool HasPlayers() override;
    bool CommitReady(std::int32_t) override;
private:
    ChapterCombatSystemOwner& system_;
    ICombatSystemColdRuntime& cold_;
    ChapterCombatStartPreparation preparation_;
    ChapterCombatTimedEvents& events_;
    ChapterCombatGameStats& stats_;
    ICombatSystemStartServices& downstream_;
    CombatSystemManagerEvents* manager_{};
};
}
