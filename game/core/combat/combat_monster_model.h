#pragma once
#include "core/combat/original_combat_data.h"
#include "core/characters/actor_playback.h"
#include "core/scene/arena_source.h"
#include "core/combat/combat_live_stats.h"
#include "core/combat/combat_skill_collection.h"
#include "core/scene/scene_player_combat_source.h"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <source_location>

namespace pal4::portable {
class CombatActorRegistry;
class CombatModelPool;
class CombatModelBinding;
class CombatActorStart;
class CombatDamageProperty final {
public:
    explicit CombatDamageProperty(CombatLiveStats& stats):stats_(stats) {}
    std::int32_t SetCurrent(std::uint32_t index,std::int32_t value) { return stats_.SetCurrentStat(index,value); }
    std::int32_t AddCurrent(std::uint32_t index,std::int32_t delta) { return stats_.AddCurrentStat(index,delta); }
private:
    CombatLiveStats& stats_;
};
class ICombatMonsterJoinServices {
public:
    virtual ~ICombatMonsterJoinServices() = default;
    virtual void RefreshModel() = 0;
    virtual std::uint32_t JoinStage() = 0;
    virtual std::uint32_t JoinScene() = 0;
};
// Owns resource/stat prerequisites and the bounded cleanup/rebuild/join path.
// It is not registered in a Combat roster; real skill effects, Player actors
// and production stage/event services are still required for a battle.
class CombatMonsterModel final {
public:
    CombatMonsterModel(const OriginalCombatData&,std::int32_t id,std::uint32_t slot);
    ~CombatMonsterModel();
    CombatMonsterModel(const CombatMonsterModel&)=delete;
    CombatMonsterModel& operator=(const CombatMonsterModel&)=delete;
    [[nodiscard]] std::int32_t Id() const noexcept;
    [[nodiscard]] std::uint32_t Slot() const noexcept;
    [[nodiscard]] std::optional<std::array<float,3>> FormationPosition() const noexcept;
    [[nodiscard]] const OriginalCombatRecord& BaseProperties() const noexcept;
    [[nodiscard]] const OriginalCombatRecord& InitialProperties() const noexcept;
    [[nodiscard]] const std::vector<std::int32_t>& PassiveSkillIds() const noexcept;
    void BindModel(CombatActorRegistry&,std::uint32_t actor,CombatModelPool&);
    [[nodiscard]] bool HasModelChild() const;
    [[nodiscard]] bool OwnsModelChild() const;
    [[nodiscard]] CombatModelBinding& ModelBinding(std::source_location caller=std::source_location::current());
    [[nodiscard]] const Actor& Model() const;
    [[nodiscard]] ActorPlayback& Playback();
    // Events must outlive the model. Binding a second time is an error.
    CombatLiveStats& BindStats(ICombatLiveStatEvents& events);
    void CopyPendingRecord(const OriginalCombatData&,std::int32_t id);
    [[nodiscard]] std::int32_t Stat(std::uint32_t) const;
    [[nodiscard]] std::int32_t HealthState() const;
    std::int32_t SetHealthState(std::uint32_t value);
    [[nodiscard]] std::int32_t CurrentStat(std::uint32_t index) const;
    std::int32_t SetCurrentStat(std::uint32_t index,std::int32_t value);
    std::int32_t SetCombatHealth(std::int32_t value,const CombatLiveStats::TryRevive& revive);
    [[nodiscard]] PlayerActorState ActorState() const;
    void ClearCurrentLootSlot(std::uint32_t slot);
    void ClearBaseLootSlot(std::uint32_t slot);
    [[nodiscard]] std::uint32_t CurrentPropertyWord(std::uint32_t index) const;
    void SetCurrentPropertyWord(std::uint32_t index,std::uint32_t bits);
    void SetParameterRaw(std::uint32_t index,std::uint32_t bits);
    std::uint32_t SetMirroredStageSlot(std::uint32_t value);
    void WritePrimaryMotionRaw(std::uint32_t value);
    void WriteResetStateRaw(std::uint32_t index,std::uint32_t value);
    void WriteScalarRaw(std::uint32_t index,std::uint32_t value);
    [[nodiscard]] std::uint32_t FacetState() const noexcept;
    void SetFacetState(std::uint32_t state);
    [[nodiscard]] std::uint32_t TurnCount() const noexcept;
    [[nodiscard]] std::int32_t AttackAddedRage() const;
    void SetTurnCount(std::uint32_t value) noexcept;
    [[nodiscard]] std::uint32_t TurnValue(std::uint32_t index) const;
    void SetTurnValue(std::uint32_t index,std::uint32_t value);
    [[nodiscard]] std::uint32_t PendingTurnEvents() const noexcept;
    void SetPendingTurnEvents(std::uint32_t value) noexcept;
    CombatSkillCollection& Skills() noexcept;
    void CleanupSkills(ICombatSkillRemovalEvents& events);
    std::int32_t RebuildStats();
    std::int32_t RebuildStats(const std::function<void()>& process_skills);
    // A subsequent rebuild replaces the property and invalidates this reference.
    CombatDamageProperty& Damage();
    // Original slot 572. Call after the entry's skill cleanup and stat rebuild.
    std::uint32_t JoinStageAndScene(ICombatMonsterJoinServices& services);
private:
    friend class CombatActorStart;
    friend class CombatSkillExecution;
    CombatLiveStats& LiveDeathStats();
    void SetStageSlot(std::uint32_t slot);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
