#pragma once
#include <cstdint>
#include <memory>
#include <functional>
#include "core/combat/combat_actor_state_event_records.h"
namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable {
class CombatActorRegistry;class CombatSkillSystemOwner;class CombatSkillExecution;
class CombatSystemManagerEvents;
// Actor facet event records are valid only while their typed callback runs.
// All collaborators, including the property chains, must outlive this owner.
class CombatActorActionEvents final : public ICombatActorStateEventRecords {
public:
    CombatActorActionEvents(CombatActorRegistry&,NativeScriptEventRouter&,
        CombatSkillSystemOwner&,CombatSkillExecution&,CombatSystemManagerEvents&);
    ~CombatActorActionEvents();
    CombatActorActionEvents(const CombatActorActionEvents&)=delete;
    CombatActorActionEvents& operator=(const CombatActorActionEvents&)=delete;
    void SetState(std::uint32_t actor,std::uint32_t state,bool notify);
    void EmitStateChanged(std::uint32_t actor);
    void StartAction(std::uint32_t actor);
    void Defend(std::uint32_t actor);
    void BeginFlee(std::uint32_t actor);
    void FleeFailed(std::uint32_t actor);
    void EndAction(std::uint32_t actor,const std::function<void(std::uint32_t,std::uint32_t)>& refresh_motion);
    [[nodiscard]] bool OwnsCurrentPayload(std::uint32_t token) const noexcept override;
    [[nodiscard]] std::uint32_t Actor(std::uint32_t token) const override;
    [[nodiscard]] std::uint32_t Facet(std::uint32_t token) const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
