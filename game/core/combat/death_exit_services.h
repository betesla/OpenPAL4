#pragma once
#include "core/combat/combat_action_end_owner.h"
#include <cstdint>

namespace pal4 { class NativeDialogSettingsSnapshot; }
namespace pal4::portable {
class CombatStartOwner; class CombatSkillExecution; class CombatActorStartFactory; class ChapterCombatRosterRetirement;

// The actor entry, retirement and loaded settings owners outlive this adapter.
class ChapterCombatDeathExitServices final : public ICombatDeathExitServices {
public:
    ChapterCombatDeathExitServices(CombatStartOwner&,CombatSkillExecution&,CombatActorStartFactory&,
        ChapterCombatRosterRetirement&,pal4::NativeDialogSettingsSnapshot&);
    std::int32_t Slot(std::uint32_t actor) override;
    std::int32_t ProgressEnabled(std::uint32_t actor) override;
    bool HasReviveStatus(std::uint32_t actor) override;
    void Retire(std::uint32_t actor) override;
    void InitializeReplacement(std::uint32_t actor,std::int32_t slot) override;
    void RecordMonsterProgress(std::uint32_t id) override;
private:
    CombatStartOwner& start_;CombatSkillExecution& skills_;CombatActorStartFactory& actors_;
    ChapterCombatRosterRetirement& retirement_;pal4::NativeDialogSettingsSnapshot& settings_;
};
}
