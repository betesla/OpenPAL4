#pragma once
#include "core/combat/combat_monster_state_events.h"
#include <memory>
#include <functional>

namespace pal4::portable {
class ChapterCombatSystemOwner;class ICombatActorStateEventRecords;
class ICombatTurnDispatcher {
public:
    virtual ~ICombatTurnDispatcher()=default;
    virtual float Rate(std::uint32_t actor)=0;
    virtual void SetProgress(std::uint32_t actor,float value)=0;
    virtual void StartTurn(std::uint32_t actor)=0;
};
// These methods access the live CombatSystem and initialized game systems.
class ICombatSchedulingContext : public ICombatSystemState {
public:
    virtual ~ICombatSchedulingContext()=default;
    virtual std::uint32_t CombatState() const=0;
    virtual void TouchSkillSystem()=0;
    virtual void TouchGlobalSystem()=0;
};

// Original roster, state and action lifecycle events. Register before CombatStageEntry
// so its same-mode Player stage callback runs after the stage insertion.
class CombatSystemManagerEvents final {
public:
    CombatSystemManagerEvents(CombatActorRegistry&,pal4::NativeScriptEventRouter&,ICombatSchedulingContext&);
    CombatSystemManagerEvents(CombatActorRegistry&,pal4::NativeScriptEventRouter&,ICombatSchedulingContext&,ChapterCombatSystemOwner&);
    ~CombatSystemManagerEvents();
    CombatSystemManagerEvents(const CombatSystemManagerEvents&)=delete;
    CombatSystemManagerEvents& operator=(const CombatSystemManagerEvents&)=delete;
    void BindStage(CombatStageEntry&);
    void UnbindStage(CombatStageEntry&);
    void Reset();
    [[nodiscard]] std::uint32_t Address() const noexcept;
    void BindActor(std::uint32_t actor);
    void RetireActor(std::uint32_t actor);
    void BindActorActionEvents(ICombatActorStateEventRecords&);
    void UnbindActorActionEvents(ICombatActorStateEventRecords&);
    void BindDeathEventRecords(ICombatActorStateEventRecords&);
    void UnbindDeathEventRecords(ICombatActorStateEventRecords&);
    void SetActionState(std::uint32_t actor,std::uint32_t state);
    [[nodiscard]] std::uint32_t ActionState(std::uint32_t actor) const;
    void SetTurnCount(std::uint32_t actor,std::uint32_t value);
    [[nodiscard]] std::uint32_t TurnCount(std::uint32_t actor) const;
    void SetLevelMirror(std::uint32_t actor,std::int32_t value);
    [[nodiscard]] std::int32_t LevelMirror(std::uint32_t actor) const;
    void SetProgress(std::uint32_t actor,float value);
    [[nodiscard]] float Progress(std::uint32_t actor) const;
    [[nodiscard]] bool HasActor(std::uint32_t actor) const noexcept;
    [[nodiscard]] bool AllObjectsReady(const std::function<std::uint32_t(std::uint32_t)>& secondary_state);
    // Bounded logical-memory view used by the shared SystemManager AoE body.
    [[nodiscard]] static constexpr std::uint32_t AoEManagerAddress() noexcept { return 0x10000000u; }
    [[nodiscard]] std::uint32_t AoEReadWord(std::uint32_t address) const;
    void AoESetProgress(std::uint32_t actor, float value);
    void AoEInvokeManagerSlot4();
    void Pause();
    // The rate and turn owners outlive this binding.
    void BindFrame(ICombatTurnDispatcher&);
    void UnbindFrame();
    std::uint8_t DispatchFrame(float seconds);
    [[nodiscard]] bool Paused() const noexcept;
    [[nodiscard]] std::size_t Count() const noexcept;
    void Close();
private:
    friend class CombatMonsterAliveEvents;
    [[nodiscard]] bool Uses(CombatActorRegistry&,pal4::NativeScriptEventRouter&,ICombatSchedulingContext&) const noexcept;
    struct Impl;std::unique_ptr<Impl> impl_;
};
// Binds real action facets before the new-actor callback can enter stage.
class CombatSchedulingStartServices final : public ICombatActorStartServices {
public:
    CombatSchedulingStartServices(CombatSystemManagerEvents&,ICombatActorStartServices&);
    void ValidateReady() override;
    void PreparePlayerSource(std::uint32_t) override;
    void PrepareMonster(CombatMonsterModel&,std::uint32_t) override;
    void ApplyMonsterEntrySkill(std::uint32_t actor,std::uint32_t skill) override{next_.ApplyMonsterEntrySkill(actor,skill);}
    void PreparePlayer(CombatPlayerModel&,std::uint32_t) override;
    void InitializeMonster(CombatMonsterModel&,std::uint32_t,std::uint32_t,CombatStageEntry&) override;
    void InitializePlayer(CombatPlayerModel&,std::uint32_t,std::uint32_t,CombatStageEntry&) override;
private:
    CombatSystemManagerEvents& manager_;ICombatActorStartServices& next_;
};
}
