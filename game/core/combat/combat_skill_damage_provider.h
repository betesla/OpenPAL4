#pragma once
#include <memory>
namespace pal4::portable {
class CombatSkillExecution;class CombatSkillSystemOwner;class CombatActorRegistry;
class CombatRoster;class CombatFormulaCatalog;
// Binds original Skill 9116 and Magic 9117 to the live actor, roster, formula and RNG owners.
class CombatSkillDamageProvider final {
public:
    CombatSkillDamageProvider(CombatSkillExecution&,CombatSkillSystemOwner&,
        CombatActorRegistry&,CombatRoster&,const CombatFormulaCatalog&);
    ~CombatSkillDamageProvider();
    CombatSkillDamageProvider(const CombatSkillDamageProvider&)=delete;
    CombatSkillDamageProvider& operator=(const CombatSkillDamageProvider&)=delete;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
