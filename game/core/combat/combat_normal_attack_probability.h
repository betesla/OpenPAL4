#pragma once

#include <cstdint>
#include <memory>
#include "core/combat/combat_normal_damage_calculator.h"

namespace pal4::portable {
class CombatActorRegistry;
class CombatFormulaCatalog;
class CombatSkillSystemOwner;

// Borrows the live registry, original formula catalog, SkillSystem and its RNG.
// Actor arguments are registry identities, not logical actor image addresses.
class CombatNormalAttackProbability final {
public:
    CombatNormalAttackProbability(CombatActorRegistry&, const CombatFormulaCatalog&,
                                  CombatSkillSystemOwner&);
    ~CombatNormalAttackProbability();
    CombatNormalAttackProbability(const CombatNormalAttackProbability&) = delete;
    CombatNormalAttackProbability& operator=(const CombatNormalAttackProbability&) = delete;

    [[nodiscard]] bool CheckHit(std::uint32_t attacker, std::uint32_t target);
    [[nodiscard]] bool CheckFloatProperty(std::uint32_t attacker, std::uint32_t target);
    [[nodiscard]] bool CheckDodge(std::uint32_t attacker, std::uint32_t target, float extra);
    [[nodiscard]] CombatDamagePair Calculate(std::uint32_t attacker, std::uint32_t target,
                                             bool skip_half);
    [[nodiscard]] CombatDamagePair CalculateExtended(std::uint32_t attacker, std::uint32_t target,
                                                     bool skip_half);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
