#pragma once
#include <cstdint>
#include <memory>
#include <span>

class ICombatEndingWindowPort;
class ChapterCombatEndingTasks;
namespace pal4::portable {
class CombatStartOwner; class ChapterCombatSystemOwner; class CombatTaskQueue;
struct UpgradeRecord;
}

// These operations must use the real actor property and Win task owners.
// CreateWin transfers ownership only after the battle queue accepts the task.
class IChapterCombatEndingActorServices {
public:
    virtual ~IChapterCombatEndingActorServices() = default;
    virtual bool IsNotStateThree(std::uint32_t actor) = 0;
    virtual void ResetProperties(std::uint32_t actor) = 0;
    virtual std::uint32_t CreateWin(std::uint32_t actor) = 0;
    virtual void CancelWin(std::uint32_t task) = 0;
};
class IChapterCombatEndingResultServices {
public:
    virtual ~IChapterCombatEndingResultServices() = default;
    virtual void CleanupCombatConsole() = 0;
    virtual void HandleLevelUp(std::uint32_t row,std::int32_t level,std::uint32_t actor,
                               std::uint32_t hint,std::uint32_t record) = 0;
};

class ChapterCombatEndingSequence final {
public:
    ChapterCombatEndingSequence(ICombatEndingWindowPort&, ChapterCombatEndingTasks&,
        pal4::portable::CombatTaskQueue& ending_queue,
        pal4::portable::CombatTaskQueue& battle_queue,
        pal4::portable::CombatStartOwner&, pal4::portable::ChapterCombatSystemOwner&,
        std::span<const pal4::portable::UpgradeRecord>, IChapterCombatEndingActorServices&,
        IChapterCombatEndingResultServices&);
    ~ChapterCombatEndingSequence();
    ChapterCombatEndingSequence(const ChapterCombatEndingSequence&) = delete;
    ChapterCombatEndingSequence& operator=(const ChapterCombatEndingSequence&) = delete;
    void Start(bool battle_flags_already_reset = false);
    void RequestStart();
    void StartPending();
    bool PendingStart() const noexcept;
    void ShowResult();
    void HideResult();
    std::uint32_t LastSequence() const noexcept;
    void Close();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
