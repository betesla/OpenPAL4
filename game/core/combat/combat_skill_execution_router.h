#pragma once
#include <cstdint>
#include <map>
#include <set>

namespace pal4::portable {
class ICombatSkillExecutionCallbacks;

// Each live actor, context, or temporary snapshot token has one explicit owner.
class CombatSkillExecutionRouter final {
public:
    void Bind(ICombatSkillExecutionCallbacks&);
    void Unbind(ICombatSkillExecutionCallbacks&);
    void Register(ICombatSkillExecutionCallbacks&,std::uint32_t token);
    void Unregister(ICombatSkillExecutionCallbacks&,std::uint32_t token);
    [[nodiscard]] ICombatSkillExecutionCallbacks& Resolve(
        std::uint32_t context,std::uint32_t actor,std::uint32_t target,
        ICombatSkillExecutionCallbacks* explicit_owner=nullptr) const;
    [[nodiscard]] bool Empty() const noexcept {return owners_.empty();}
private:
    std::set<ICombatSkillExecutionCallbacks*> owners_;
    std::map<std::uint32_t,ICombatSkillExecutionCallbacks*> tokens_;
};
}
