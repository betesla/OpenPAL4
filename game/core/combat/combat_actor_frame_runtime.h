#pragma once
#include <functional>
#include <memory>

namespace pal4::portable {
class CombatActorRegistry;
class CombatSceneRender;
class CombatStageEntry;

// Borrows all dependencies; the callbacks must update the live owners.
class CombatActorFrameRuntime final {
public:
    using Update = std::function<void(float)>;
    CombatActorFrameRuntime(CombatActorRegistry&,CombatStageEntry&,CombatSceneRender&,
                            Update player_activities,Update monster_activities,Update tasks);
    ~CombatActorFrameRuntime();
    CombatActorFrameRuntime(const CombatActorFrameRuntime&)=delete;
    CombatActorFrameRuntime& operator=(const CombatActorFrameRuntime&)=delete;
    void Advance(float elapsed);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
