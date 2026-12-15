#pragma once
#include <cstdint>
namespace pal4 {class IAnimationEventQueueActivityRuntime;}
namespace pal4::portable {class ChapterCombatStatsActors;class CombatPlayerStateEvents;}
namespace pal4::sdl_game {
// The actual actor-visual queues and event owners outlive the live battle.
class ICombatActorVisualServices {
public:
    virtual ~ICombatActorVisualServices()=default;
    virtual void SynchronizeRoster()=0;
    virtual void BindStats(portable::ChapterCombatStatsActors&)=0;
    virtual void UnbindStats(portable::ChapterCombatStatsActors&)=0;
    virtual void BindPlayerEvents(portable::CombatPlayerStateEvents&)=0;
    virtual void UpdatePlayers(float)=0;
    virtual void UpdateMonsters(float)=0;
    virtual void Render()=0;
    virtual pal4::IAnimationEventQueueActivityRuntime& Activities()=0;
    virtual void DispatchConsole(std::uint32_t,std::uint32_t)=0;
    virtual void ShowImmunity(std::uint32_t actor)=0;
    virtual void Close()=0;
};
}
