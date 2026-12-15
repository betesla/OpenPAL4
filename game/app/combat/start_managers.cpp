#include "start_managers.h"
#include "core/objects/game_object_frame_lifecycle.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_task_queue.h"
#include <stdexcept>
namespace pal4::sdl_game {
ChapterCombatStartManagers::ChapterCombatStartManagers(portable::ChapterCombatSystemOwner& system,
    portable::CombatActorManagerIdentity& manager,IGameObjectFrameLifecycleRuntime& frame)
    :system_(system),manager_(manager),frame_(frame){}
void ChapterCombatStartManagers::BindStart(portable::CombatStartOwner& start,portable::CombatTaskQueue& tasks){
    if(start_)throw std::logic_error("Combat Start managers already bound");
    start_=&start;tasks_=&tasks;
}
void ChapterCombatStartManagers::UnbindStart(portable::CombatStartOwner& start){
    if(start_!=&start || start.StageEntry() || start.Registry().Size())throw std::logic_error("Combat Start managers still own a roster");
    start_=nullptr;tasks_=nullptr;
}
void ChapterCombatStartManagers::ClearCombatRosters(){
    if(!start_ || !tasks_ || start_->StageEntry() || start_->Registry().Size())
        throw std::logic_error("Combat roster must retire through Start before manager reset");
    tasks_->ResetFlags();
}
void ChapterCombatStartManagers::InitializeCombatGameManager(){
    if(!start_ || !manager_.Token() || system_.ReadWord(system_.Token()+424u)!=manager_.Token() ||
       frame_.CombatSystem()!=system_.Token())
        throw std::logic_error("Combat game manager is not published");
    (void)GameObjectFrameLifecycle::Initialize(manager_.Token(),frame_);
}
}
