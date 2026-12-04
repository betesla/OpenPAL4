#pragma once
#include <cstdint>

namespace pal4::portable {
class CombatSkillExecution;

// Borrows the same property owners used by skill execution.
class CombatActorStateQueries final {
public:
    explicit CombatActorStateQueries(CombatSkillExecution& skills) noexcept : skills_(skills) {}
    [[nodiscard]] std::uint32_t PrimaryState(std::uint32_t actor) const;
    [[nodiscard]] std::uint32_t CombatMode(std::uint32_t actor) const;
    [[nodiscard]] std::uint32_t SecondaryState(std::uint32_t actor) const;
    [[nodiscard]] std::uint32_t ActionState(std::uint32_t actor) const;
    [[nodiscard]] double AttackFactor(std::uint32_t actor,std::uint32_t index) const;
    [[nodiscard]] bool IsUnavailable(std::uint32_t actor) const;
private:
    CombatSkillExecution& skills_;
};
}
