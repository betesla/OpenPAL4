#pragma once
#include "core/combat/combat_monster_ready_owner.h"
#include <functional>
#include <memory>
#include <string_view>
namespace pal4::portable {
class CombatAiDecisionOwner;class CombatActorRegistry;class CombatActorStateQueries;class CombatAttackActions;
class CombatSkillExecution;class CombatSkillSystemOwner;class CombatStageEntry;struct OriginalCombatData;
class Inventory;
enum class CombatAiSkillKind {magic,stunt};
// Implementations own each returned task until Publish succeeds or Discard
// completes. The caller may own several unpublished candidates at once.
class ICombatAiTaskDomains {
public:
    virtual ~ICombatAiTaskDomains()=default;
    virtual std::uint32_t CreateSkill(CombatAiSkillKind,std::uint32_t skill,std::uint32_t source,std::uint32_t target)=0;
    virtual std::uint32_t CreateFlee(std::uint32_t source)=0;
    virtual std::string_view Name(std::uint32_t task)=0;
    virtual bool Publish(std::uint32_t task)=0;
    virtual void Discard(std::uint32_t task)=0;
};
// Normal attack uses the shared probability, candidate and target-weight logic.
// Selected non-normal branches reject until their task domains are bound.
class CombatAiActions final:public ICombatMonsterAi {
public:
    using ActionLog=std::function<void(std::uint32_t,std::string_view,std::string_view,std::uint8_t,std::uint32_t,std::uint32_t)>;
    using TargetLog=std::function<void(std::uint32_t,std::string_view,std::string_view,std::uint32_t)>;
    CombatAiActions(CombatAiDecisionOwner&,CombatActorRegistry&,CombatActorStateQueries&,CombatAttackActions&,
        CombatSkillExecution&,CombatSkillSystemOwner&,CombatStageEntry&,const OriginalCombatData&,ActionLog,TargetLog,
        ICombatAiTaskDomains* = nullptr,const Inventory* = nullptr);
    ~CombatAiActions() override;
    void Process(std::uint32_t actor) override;
    [[nodiscard]] bool LastActionPosted() const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
