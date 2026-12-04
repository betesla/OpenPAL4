#include "core/combat/scheduling.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_skill_system_owner.h"
#include <stdexcept>
#include <utility>
namespace pal4::portable {
ChapterCombatScheduling::ChapterCombatScheduling(ChapterCombatSystemOwner& system,CombatSkillSystemOwner& skill,
    std::function<void()> global):system_(system),skill_(skill),touch_global_(std::move(global)){
    if(!touch_global_)throw std::invalid_argument("Combat scheduling requires the live global System accessor");
}
std::uint32_t ChapterCombatScheduling::TargetId()const{return system_.ReadWord(system_.Token()+444u);}
void ChapterCombatScheduling::SetState(std::uint32_t state){system_.Frame().phase=state;}
std::uint32_t ChapterCombatScheduling::CombatState()const{return system_.Frame().phase;}
void ChapterCombatScheduling::TouchSkillSystem(){(void)skill_.Construct();}
void ChapterCombatScheduling::TouchGlobalSystem(){touch_global_();}
}
