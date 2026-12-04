#pragma once
#include <cstdint>
#include <memory>
namespace pal4::portable {
class CombatActorRegistry;class CombatStageEntry;class ChapterCombatSystemOwner;
class CombatFormulaCatalog;class SoundServices;class ICombatNormalAttackEffects;
// Borrows the canonical battle, actor, sound and effect owners.
class CombatNormalAttackProcessor final {
public:
    CombatNormalAttackProcessor(CombatActorRegistry&,CombatStageEntry&,ChapterCombatSystemOwner&,
        const CombatFormulaCatalog&,SoundServices&,ICombatNormalAttackEffects&);
    ~CombatNormalAttackProcessor();
    CombatNormalAttackProcessor(const CombatNormalAttackProcessor&)=delete;
    CombatNormalAttackProcessor& operator=(const CombatNormalAttackProcessor&)=delete;
    std::uint8_t Process(std::uint32_t embedded_task);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
