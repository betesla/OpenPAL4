#pragma once
#include <cstdint>
#include <memory>
namespace pal4::portable {
class CombatActorRegistry;class CombatSkillExecution;class ChapterCombatStatsActors;
class ICombatNormalAttackActorServices;
// Borrows the live actor/property owners and synchronous typed event dispatcher.
class CombatStuntActorEvents final {
public:
    CombatStuntActorEvents(CombatActorRegistry&,CombatSkillExecution&,ChapterCombatStatsActors&,ICombatNormalAttackActorServices&);
    ~CombatStuntActorEvents();
    CombatStuntActorEvents(const CombatStuntActorEvents&)=delete;
    CombatStuntActorEvents& operator=(const CombatStuntActorEvents&)=delete;
    void Stunt(std::uint32_t source,std::uint32_t target,std::uint32_t stunt_record);
    void Received(std::uint32_t target,std::uint32_t source);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
