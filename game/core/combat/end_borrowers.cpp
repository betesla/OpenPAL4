#include "core/combat/end_borrowers.h"
#include "core/combat/combat_miss_actions.h"
#include "core/combat/combat_dead_task_domain.h"
#include "core/combat/combat_reaction_owner.h"
#include "core/combat/combat_manager_preview_events.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_target_command_owner.h"
#include <stdexcept>
#include <utility>
namespace pal4::portable {
ChapterCombatEndBorrowers::ChapterCombatEndBorrowers(CombatMissActions& miss,CombatDeadTaskDomain& death,
    CombatReactionOwner& reaction,CombatManagerPreviewEvents& preview,ChapterCombatStatsActors& stats,CombatTargetCommandOwner& target)
    :miss_(miss),death_(death),reaction_(reaction),preview_(preview),stats_(stats),target_(target){}
void ChapterCombatEndBorrowers::Retire(){
    target_.Close();miss_.Close();death_.Close();reaction_.Close();preview_.Close();
    if(retire_visuals_)retire_visuals_();
    stats_.Close();
}
void ChapterCombatEndBorrowers::BindVisualRetirement(std::function<void()> value){
    if(retire_visuals_ || !value)throw std::invalid_argument("Combat End visual owner is unavailable or already bound");
    retire_visuals_=std::move(value);
}
}
