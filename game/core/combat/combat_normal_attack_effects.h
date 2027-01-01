#pragma once

#include <cstdint>
#include <exception>
#include <memory>

namespace pal4::portable {
// Actor arguments are registry IDs. Implementations own and register real
// reaction tasks on the same queue as the initiating attack.
class ICombatReactionTasks {
public:
    virtual ~ICombatReactionTasks() = default;
    virtual std::uint8_t RegisterWounded(std::uint32_t target,std::uint32_t source) = 0;
    virtual std::uint8_t RegisterMiss(std::uint32_t source,std::uint32_t target) = 0;
    virtual std::uint8_t RegisterFendOff(std::uint32_t source,std::uint32_t target) = 0;
};
// Synchronous AMF impact boundary. Both arguments are logical addresses in
// the combat system's domain; implementations own no caller task memory.
class ICombatNormalAttackEffects {
public:
    virtual ~ICombatNormalAttackEffects() = default;
    // Process owns the whole target list. A direct Handle (e.g. a one-target
    // caller) opens the same scope; nested target calls borrow the outer pin.
    class Impact final {
    public:
        explicit Impact(ICombatNormalAttackEffects& effects)
            : effects_(effects), errors_(std::uncaught_exceptions()) { effects_.BeginImpact(); }
        ~Impact() { effects_.EndImpact(std::uncaught_exceptions() == errors_); }
        Impact(const Impact&) = delete;
        Impact& operator=(const Impact&) = delete;
    private:
        ICombatNormalAttackEffects& effects_;
        int errors_;
    };
    [[nodiscard]] virtual std::uint8_t Handle(std::uint32_t task,
                                              std::uint32_t target) = 0;
private:
    virtual void BeginImpact() {}
    virtual void EndImpact(bool) noexcept {}
};

class CombatActorRegistry;
class ChapterCombatSystemOwner;
class CombatSkillExecution;
class CombatNormalAttackProbability;
class ICombatActorEventDispatcher;
class CombatActorStateQueries;
class CombatSystemManagerEvents;
class CombatSkillSystemOwner;
class CombatMonsterStateEvents;

// Actual actor virtuals not owned by the damage/property adapters.
class ICombatNormalAttackActorServices {
public:
    virtual ~ICombatNormalAttackActorServices() = default;
    virtual bool ReadyForAction(std::uint32_t actor) = 0;
    virtual std::uint32_t PrimaryMotionState(std::uint32_t actor) = 0;
    virtual std::uint32_t SetPrimaryMotionState(std::uint32_t actor,std::uint32_t value) = 0;
    virtual std::uint32_t CombatMode(std::uint32_t actor) = 0;
    virtual bool BlocksReflectedDamage(std::uint32_t actor) = 0;
    virtual std::int32_t AttackMetric(std::uint32_t actor,std::uint32_t target,std::uint32_t slot) = 0;
};

// Slot 148 performs a property action and may replace a status node.
class ICombatPrimaryStateTransition {
public:
    virtual ~ICombatPrimaryStateTransition() = default;
    virtual std::uint32_t SetPrimaryMotionState(std::uint32_t actor,std::uint32_t value) = 0;
};
// Implements the normal-hit reset-to-zero path. Timed field60=40 skills
// require the not-yet-bound conditional list retirement and are rejected.
class CombatPrimaryStateTransition final : public ICombatPrimaryStateTransition {
public:
    CombatPrimaryStateTransition(CombatActorRegistry&,CombatSkillExecution&,
        CombatSkillSystemOwner&,CombatMonsterStateEvents&);
    std::uint32_t SetPrimaryMotionState(std::uint32_t actor,std::uint32_t value) override;
private:
    CombatActorRegistry& registry_;CombatSkillExecution& skills_;
    CombatSkillSystemOwner& system_;CombatMonsterStateEvents& events_;
};
class CombatNormalAttackActorServices final : public ICombatNormalAttackActorServices {
public:
    CombatNormalAttackActorServices(CombatActorRegistry&,CombatSkillExecution&,
        CombatActorStateQueries&,CombatSystemManagerEvents&,ICombatPrimaryStateTransition&);
    bool ReadyForAction(std::uint32_t actor) override;
    std::uint32_t PrimaryMotionState(std::uint32_t actor) override;
    std::uint32_t SetPrimaryMotionState(std::uint32_t actor,std::uint32_t value) override;
    std::uint32_t CombatMode(std::uint32_t actor) override;
    bool BlocksReflectedDamage(std::uint32_t actor) override;
    std::int32_t AttackMetric(std::uint32_t actor,std::uint32_t target,std::uint32_t slot) override;
private:
    CombatActorRegistry& registry_;CombatSkillExecution& skills_;CombatActorStateQueries& states_;
    CombatSystemManagerEvents& manager_;ICombatPrimaryStateTransition& transition_;
};

class CombatNormalAttackEffects final : public ICombatNormalAttackEffects {
public:
    CombatNormalAttackEffects(CombatActorRegistry&,ChapterCombatSystemOwner&,
        CombatSkillExecution&,CombatNormalAttackProbability&,ICombatActorEventDispatcher&,
        ICombatNormalAttackActorServices&,ICombatReactionTasks&);
    ~CombatNormalAttackEffects() override;
    CombatNormalAttackEffects(const CombatNormalAttackEffects&)=delete;
    CombatNormalAttackEffects& operator=(const CombatNormalAttackEffects&)=delete;
    std::uint8_t Handle(std::uint32_t task,std::uint32_t target) override;
private:
    void BeginImpact() override;
    void EndImpact(bool success) noexcept override;
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
