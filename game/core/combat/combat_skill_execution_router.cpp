#include "core/combat/combat_skill_execution_router.h"
#include <stdexcept>

namespace pal4::portable {
void CombatSkillExecutionRouter::Bind(ICombatSkillExecutionCallbacks& owner) {
    if(!owners_.insert(&owner).second)throw std::logic_error("skill execution owner already bound");
}
void CombatSkillExecutionRouter::Unbind(ICombatSkillExecutionCallbacks& owner) {
    if(!owners_.contains(&owner))throw std::logic_error("foreign skill execution owner");
    for(const auto& [token,registered]:tokens_) {
        (void)token;if(registered==&owner)throw std::logic_error("skill execution owner has live tokens");
    }
    owners_.erase(&owner);
}
void CombatSkillExecutionRouter::Register(ICombatSkillExecutionCallbacks& owner,std::uint32_t token) {
    if(!token || !owners_.contains(&owner))throw std::logic_error("invalid skill execution token owner");
    if(!tokens_.emplace(token,&owner).second)throw std::logic_error("skill execution token already owned");
}
void CombatSkillExecutionRouter::Unregister(ICombatSkillExecutionCallbacks& owner,std::uint32_t token) {
    const auto found=tokens_.find(token);
    if(found==tokens_.end() || found->second!=&owner)throw std::logic_error("foreign skill execution token");
    tokens_.erase(found);
}
ICombatSkillExecutionCallbacks& CombatSkillExecutionRouter::Resolve(
    std::uint32_t context,std::uint32_t actor,std::uint32_t target,
    ICombatSkillExecutionCallbacks* explicit_owner) const {
    if(explicit_owner && !owners_.contains(explicit_owner))
        throw std::logic_error("foreign explicit skill execution owner");
    auto* result=explicit_owner;
    for(const auto token:{context,actor,target}) {
        if(!token)continue;
        const auto found=tokens_.find(token);
        if(found==tokens_.end())throw std::logic_error("unowned skill execution token");
        if(result && result!=found->second)throw std::logic_error("cross-owner skill execution is not bound");
        result=found->second;
    }
    if(!result)throw std::logic_error("skill execution owner is ambiguous");
    return *result;
}
}
