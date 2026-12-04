#pragma once

#include "core/combat/combat_game_event_iterations.h"
#include "core/combat/combat_actor_event_dispatcher.h"
#include "core/combat/combat_actor_state_event_records.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>

namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable {
class ChapterCombatSystemOwner;
class ChapterCombatGameStats;
class CombatStartOwner;
class CombatSkillExecution;
class CombatJointEventOwner;
class CombatActorActionEvents;

// These fields have no portable owner yet. Implementations must query the
// actual actor's virtual168 and +832, respectively, rather than cache values.
class ICombatStatsMotionFields {
public:
    virtual ~ICombatStatsMotionFields() = default;
    virtual std::uint32_t SecondaryMotionState(std::uint32_t actor) = 0;
    virtual std::uint32_t Metric832(std::uint32_t actor) = 0;
};

// Borrows the live Start roster, models, property chains and stats. Create
// after world binding and destroy before actor retirement. Typed event records
// exist only during DispatchActorEvent's synchronous router dispatch.
class ChapterCombatStatsActors final : public ICombatGameEventIterationRuntime,
                                      public ICombatActorEventDispatcher,
                                      public ICombatActorStateEventRecords {
public:
    ChapterCombatStatsActors(CombatStartOwner&, ChapterCombatSystemOwner&,
        ChapterCombatGameStats&, CombatSkillExecution&, NativeScriptEventRouter&,
        ICombatStatsMotionFields&);
    ~ChapterCombatStatsActors() override;
    ChapterCombatStatsActors(const ChapterCombatStatsActors&) = delete;
    ChapterCombatStatsActors& operator=(const ChapterCombatStatsActors&) = delete;

    std::uint32_t DispatchActorEvent(std::string_view name,std::uint32_t actor,
                                    std::optional<std::uint32_t> target = std::nullopt) override;
    std::uint32_t DispatchActorDetailEvent(std::string_view name,std::uint32_t actor,
                                           std::uint32_t target,std::uint32_t detail);
    void BindActorEvents(CombatActorActionEvents&);
    void UnbindActorEvents(CombatActorActionEvents&);
    // Resolver is valid only during its synchronous protection event.
    void BindProtectionResolver(std::function<std::optional<std::uint32_t>(std::uint32_t)>);
    void UnbindProtectionResolver();
    // Must unbind before the joint event owner is destroyed.
    void BindJointEvents(CombatJointEventOwner&);
    void UnbindJointEvents(CombatJointEventOwner&);
    [[nodiscard]] bool OwnsCurrentPayload(std::uint32_t) const noexcept override;
    [[nodiscard]] std::uint32_t Actor(std::uint32_t token) const override;
    [[nodiscard]] std::uint32_t Target(std::uint32_t token) const;
    [[nodiscard]] std::uint32_t DecodeActorIdentity(std::uint32_t) const;
    void Close();
    std::uint32_t ReadWord(std::uint32_t) override;
    void WriteWord(std::uint32_t,std::uint32_t) override;
    std::uint32_t ActorFromFacet(std::uint32_t) override;
    std::uint32_t UpdateStat(std::uint32_t,std::uint32_t,std::uint32_t) override;
    std::uint32_t GetActorManager() override;
    std::uint32_t CreateIterator(std::uint32_t) override;
    std::uint32_t IteratorDone(std::uint32_t) override;
    std::uint32_t IteratorCurrent(std::uint32_t) override;
    void IteratorAdvance(std::uint32_t) override;
    std::uint32_t DestroyIterator(std::uint32_t,std::uint32_t) override;
    std::uint32_t MonsterState(std::uint32_t) override;
    std::uint32_t ActorProperty52(std::uint32_t,std::uint32_t) override;
    std::uint32_t ActorProperty48(std::uint32_t,std::uint32_t) override;
    std::uint32_t ActorMetric252(std::uint32_t) override;
    std::int32_t AverageProperty4(std::uint32_t) override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
