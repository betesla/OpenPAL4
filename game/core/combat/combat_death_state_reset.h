#pragma once
#include <cstdint>
#include <functional>
namespace pal4::portable {
class CombatActorRegistry;
class CombatSkillExecution;
class CombatSkillSystemOwner;
class CombatMonsterStateEvents;
class CombatDeathStateReset final {
public:
    CombatDeathStateReset(CombatActorRegistry&, CombatSkillExecution&,
                          CombatSkillSystemOwner&, CombatMonsterStateEvents&,
                          std::function<void(std::uint32_t,float)> alpha_reset = {});
    void Validate(std::uint32_t actor);
    void Reset(std::uint32_t actor);
    // Shared actor slot196 / property action7 for an empty, base-only owner.
    void ResetTurnProperty(std::uint32_t actor);
    void SetTurnProperty(std::uint32_t actor,std::uint32_t value);
private:
    CombatActorRegistry& registry_;
    CombatSkillExecution& skills_;
    CombatMonsterStateEvents& events_;
    std::function<void(std::uint32_t,float)> alpha_reset_;
};
}
