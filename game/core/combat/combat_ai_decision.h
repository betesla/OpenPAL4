#pragma once
#include "core/characters/ai_action_task.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
namespace pal4::portable {
class CombatAiCatalog;class CombatActorRegistry;class CombatActorStateQueries;class CombatSkillExecution;class CombatStageEntry;class CombatSystemManagerEvents;
struct CombatAiDecision {std::uint32_t actor{},type{},config{},property{};pal4::AiTeamState team{};pal4::AiEnemyState enemy{};};
class CombatAiDecisionOwner final {
public:
    using Log=std::function<void(std::uint32_t,std::string_view,std::string_view,const pal4::AiActorStateLog&)>;
    using Missing=std::function<void(std::uint32_t)>;
    CombatAiDecisionOwner(const CombatAiCatalog&,CombatActorRegistry&,CombatActorStateQueries&,
        CombatSkillExecution&,CombatStageEntry&,CombatSystemManagerEvents&,Log,Missing);
    ~CombatAiDecisionOwner();
    CombatAiDecision Choose(std::uint32_t actor);
    [[nodiscard]] std::uint32_t ReadWord(std::uint32_t address) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
