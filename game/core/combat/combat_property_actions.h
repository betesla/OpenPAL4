#pragma once
#include "core/combat/combat_view_action.h"

#include "core/combat/combat_stunt_actions.h"
#include <memory>

namespace pal4::portable {
struct OriginalDatabaseCatalogs;
struct CombatPropertyRecord;
class ArenaSource;
class ChapterCombatStatsActors;

struct CombatPropertyActionDependencies {
    CombatStuntActionDependencies common;
    const OriginalDatabaseCatalogs& database;
    ChapterCombatStatsActors& stats;
    ArenaSource* projectile_resources{};
    bool hostile_effects{};
};

// The battle queue borrows this domain. Retire its live and replay tasks
// before Close, and retain the battle dependencies until after Close.
class CombatPropertyActions final : public pal4::INativeCombatTaskDomain {
public:
    [[nodiscard]] CombatViewAction ViewAction(std::uint32_t task) const;
    explicit CombatPropertyActions(CombatPropertyActionDependencies);
    ~CombatPropertyActions() override;
    void Close();
    std::uint32_t Create(std::uint32_t item,std::uint32_t source,std::uint32_t target);
    void Discard(std::uint32_t task);
    std::string_view Name(std::uint32_t task);
    [[nodiscard]] const CombatPropertyRecord* Record(std::uint32_t item) const noexcept;
    [[nodiscard]] bool Supports(std::uint32_t item) const;
    [[nodiscard]] bool CanPlayerUse(std::uint32_t item,std::uint32_t source) const;
    [[nodiscard]] bool OwnsRecord(std::uint32_t) const noexcept;
    bool Owns(std::uint32_t) const noexcept override;
    bool Ready(std::uint32_t) const override;
    bool Enabled(std::uint32_t) const override;
    void SetEnabled(std::uint32_t,bool) override;
    std::uint32_t Identity(std::uint32_t) const override;
    bool Processed(std::uint32_t) const override;
    void Prepare(std::uint32_t) override;
    void BeginWaiting(std::uint32_t) override;
    void Update(std::uint32_t,float) override;
    void Stop(std::uint32_t) override;
    std::uint32_t ResultEvent(std::uint32_t) override;
    void Cancel(std::uint32_t) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
