#pragma once
#include <cstdint>
#include <memory>
namespace pal4::portable {
class CombatActorRegistry;class CombatSkillExecution;class ChapterCombatStatsActors;class ICombatNormalAttackActorServices;
class CombatMagicActorEvents final {
public:
    CombatMagicActorEvents(CombatActorRegistry&,CombatSkillExecution&,ChapterCombatStatsActors&,ICombatNormalAttackActorServices&);
    ~CombatMagicActorEvents();
    void Cast(std::uint32_t source,std::uint32_t target,std::uint32_t record);
    void Received(std::uint32_t target,std::uint32_t source);
    void Missed(std::uint32_t source,std::uint32_t target);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
