#pragma once
#include <cstdint>
#include <memory>
namespace pal4::portable {
class CombatActorRegistry;class CombatSkillExecution;class ChapterCombatStatsActors;class ICombatNormalAttackActorServices;
class CombatPropertyActorEvents final {
public:
    CombatPropertyActorEvents(CombatActorRegistry&,CombatSkillExecution&,ChapterCombatStatsActors&,ICombatNormalAttackActorServices&);
    ~CombatPropertyActorEvents();
    void Use(std::uint32_t source,std::uint32_t target,std::uint32_t record);
    void Received(std::uint32_t target,std::uint32_t source);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
