#pragma once
#include "core/combat/combat_system_manager_events.h"
#include <functional>
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatSkillSystemOwner;
// The global-system accessor must address the live application singleton.
class ChapterCombatScheduling final : public ICombatSchedulingContext {
public:
    ChapterCombatScheduling(ChapterCombatSystemOwner&,CombatSkillSystemOwner&,std::function<void()> touch_global);
    std::uint32_t TargetId() const override;
    void SetState(std::uint32_t) override;
    std::uint32_t CombatState() const override;
    void TouchSkillSystem() override;
    void TouchGlobalSystem() override;
private:
    ChapterCombatSystemOwner& system_;CombatSkillSystemOwner& skill_;std::function<void()> touch_global_;
};
}
