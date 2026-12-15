#pragma once
#include "ending_sequence.h"

namespace pal4::portable {
class CombatActorRegistry;
class CombatSkillExecution;
class CombatDeathStateReset;
class CombatWinActions;
}

// The referenced actors, property owners and bound Win domain outlive this adapter.
class ChapterCombatEndingActorServices final : public IChapterCombatEndingActorServices {
public:
    ChapterCombatEndingActorServices(pal4::portable::CombatActorRegistry&,
        pal4::portable::CombatSkillExecution&, pal4::portable::CombatDeathStateReset&,
        pal4::portable::CombatWinActions&) noexcept;
    bool IsNotStateThree(std::uint32_t actor) override;
    void ResetProperties(std::uint32_t actor) override;
    std::uint32_t CreateWin(std::uint32_t actor) override;
    void CancelWin(std::uint32_t task) override;
private:
    pal4::portable::CombatActorRegistry& actors_;
    pal4::portable::CombatSkillExecution& skills_;
    pal4::portable::CombatDeathStateReset& reset_;
    pal4::portable::CombatWinActions& win_;
};
