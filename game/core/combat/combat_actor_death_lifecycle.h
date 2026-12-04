#pragma once
#include "core/combat/combat_dead_task_domain.h"
#include <cstdint>
#include <memory>
namespace pal4::portable {
class CombatActorRegistry;class CombatSkillExecution;class CombatActorActionEvents;
class CombatSystemManagerEvents;class ChapterCombatStatsActors;class CombatDeathStateReset;
// Player and empty-skill Monster actor544 paths. Skill-bearing Player equipment
// and Monster skills remain unsupported. All borrowed owners outlive it.
class CombatActorDeathLifecycle final:public ICombatDeathLifecycle {
public:
    CombatActorDeathLifecycle(CombatActorRegistry&,CombatSkillExecution&,CombatActorActionEvents&,
        CombatSystemManagerEvents&,ChapterCombatStatsActors&,CombatDeathStateReset&);
    ~CombatActorDeathLifecycle() override;
    CombatActorDeathLifecycle(const CombatActorDeathLifecycle&)=delete;
    CombatActorDeathLifecycle& operator=(const CombatActorDeathLifecycle&)=delete;
    void BecomeDead(std::uint32_t actor,std::uint32_t cause) override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
