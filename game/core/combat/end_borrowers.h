#pragma once
#include <functional>
namespace pal4::portable {
class CombatMissActions;class CombatDeadTaskDomain;class CombatReactionOwner;
class CombatManagerPreviewEvents;class ChapterCombatStatsActors;
class CombatTargetCommandOwner;
// These owners borrow the current roster or task queue. Run only after the
// attack queue has been cleared, and before the roster leaves the stage.
class ChapterCombatEndBorrowers final {
public:
    ChapterCombatEndBorrowers(CombatMissActions&,CombatDeadTaskDomain&,CombatReactionOwner&,
                              CombatManagerPreviewEvents&,ChapterCombatStatsActors&,CombatTargetCommandOwner&);
    void Retire();
    // The bound owner must release its actual actor activities and subscriptions.
    void BindVisualRetirement(std::function<void()>);
private:
    CombatMissActions& miss_;CombatDeadTaskDomain& death_;CombatReactionOwner& reaction_;
    CombatManagerPreviewEvents& preview_;ChapterCombatStatsActors& stats_;
    CombatTargetCommandOwner& target_;
    std::function<void()> retire_visuals_;
};
}
