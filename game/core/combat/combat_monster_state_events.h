#pragma once
#include "core/combat/combat_actor_start.h"
#include <memory>

namespace pal4::portable {
// This is the same state owner used by Combat Start/Update, not a copied value.
class ICombatSystemState {
public:
    virtual ~ICombatSystemState()=default;
    virtual std::uint32_t TargetId() const=0;
    virtual void SetState(std::uint32_t)=0;
};
class ICombatMonsterStateServices {
public:
    virtual ~ICombatMonsterStateServices()=default;
    virtual ICombatSystemState& CanonicalState()=0;
    virtual void MirrorLevel(CombatMonsterModel&,std::int32_t)=0;
    // Executes the real actor alive/state, skill and property chain.
    virtual void BecomeAlive(CombatMonsterModel&,std::uint32_t actor)=0;
};
struct CombatStatEventRecord {
    std::uint32_t actor{},index{};
    std::int32_t previous{},requested{};
};
// Records are valid only during synchronous dispatch. Retire actors before
// unregistering them; keep this owner alive until the models are destroyed.
class CombatMonsterStateEvents final {
public:
    CombatMonsterStateEvents(CombatActorRegistry&,pal4::NativeScriptEventRouter&,
                             ICombatSystemState&,ICombatMonsterStateServices&);
    ~CombatMonsterStateEvents();
    CombatMonsterStateEvents(const CombatMonsterStateEvents&)=delete;
    CombatMonsterStateEvents& operator=(const CombatMonsterStateEvents&)=delete;
    CombatLiveStats& BindMonster(std::uint32_t actor,CombatMonsterModel&);
    void RetireMonster(std::uint32_t actor);
    void EmitParameterChange(std::uint32_t actor,std::uint32_t index,std::int32_t previous,std::int32_t current);
    void EmitPrimaryStateChange(std::uint32_t actor,std::int32_t previous,std::int32_t current);
    void EmitStateChange(std::uint32_t actor,std::uint32_t index,std::int32_t previous,std::int32_t current);
    [[nodiscard]] const CombatStatEventRecord& Record(std::uint32_t token) const;
    [[nodiscard]] bool OwnsCurrentPayload(std::uint32_t token) const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};

// Production composition: bind real stats/event ownership at creation, then
// forward remaining full-entry work to required actual actor services.
class CombatMonsterStatStartServices final : public ICombatActorStartServices {
public:
    CombatMonsterStatStartServices(CombatMonsterStateEvents&,ICombatActorStartServices&);
    void ValidateReady() override;
    void PreparePlayerSource(std::uint32_t) override;
    void PrepareMonster(CombatMonsterModel&,std::uint32_t) override;
    void ApplyMonsterEntrySkill(std::uint32_t actor,std::uint32_t skill) override{next_.ApplyMonsterEntrySkill(actor,skill);}
    void PreparePlayer(CombatPlayerModel&,std::uint32_t) override;
    void InitializeMonster(CombatMonsterModel&,std::uint32_t,std::uint32_t,CombatStageEntry&) override;
    void InitializePlayer(CombatPlayerModel&,std::uint32_t,std::uint32_t,CombatStageEntry&) override;
private:
    CombatMonsterStateEvents& events_;ICombatActorStartServices& next_;
};
}
