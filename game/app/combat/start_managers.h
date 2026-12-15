#pragma once
#include "combat_host_services.h"
namespace pal4 {class IGameObjectFrameLifecycleRuntime;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorManagerIdentity;class CombatStartOwner;class CombatTaskQueue;
}
namespace pal4::sdl_game {
// The frame runtime owns the real camera, game object and effect-system
// initialization dependencies. All dependencies outlive this binding.
class ChapterCombatStartManagers final : public IChapterCombatStartManagers {
public:
    ChapterCombatStartManagers(portable::ChapterCombatSystemOwner&,portable::CombatActorManagerIdentity&,
        IGameObjectFrameLifecycleRuntime&);
    void BindStart(portable::CombatStartOwner&,portable::CombatTaskQueue&);
    void UnbindStart(portable::CombatStartOwner&);
    void ClearCombatRosters() override;
    void InitializeCombatGameManager() override;
private:
    portable::ChapterCombatSystemOwner& system_;portable::CombatActorManagerIdentity& manager_;
    IGameObjectFrameLifecycleRuntime& frame_;portable::CombatTaskQueue* tasks_{};
    portable::CombatStartOwner* start_{};
};
}
