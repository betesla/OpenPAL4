#pragma once
#include "core/characters/monster_scene_runtime.h"
#include <memory>
#include <string_view>
namespace pal4::portable {
class MonsterSceneRuntime;
class MonsterSceneGraphics;
class SceneCollision;
// Scene-owned collision registrations and 51A0B0 secondary fade records.
// The graphics and collision owners must outlive this object.
class MonsterSceneLifecycle final : public IMonsterSceneLifecycle {
public:
    MonsterSceneLifecycle(MonsterSceneRuntime&,MonsterSceneGraphics&,SceneCollision&);
    ~MonsterSceneLifecycle();
    MonsterSceneLifecycle(const MonsterSceneLifecycle&)=delete;
    MonsterSceneLifecycle& operator=(const MonsterSceneLifecycle&)=delete;
    bool Enqueue(SceneMonsterHandle);
    // Scene-entry UnregisterObjectClump: keep the drawable fade record alive.
    void UnregisterMovement(SceneMonsterHandle);
    // Reapply the original shared script-character entry callbacks to this
    // actor's retained graphics, collision and motion owners.
    std::uint32_t EnterScript(SceneMonsterHandle);
    std::uint32_t LeaveScript(SceneMonsterHandle);
    // Mirrors native WorldState::RemoveMonsterByName (IDA 0x58f080): a miss
    // returns zero; a hit returns the existing arena leave callback result.
    std::uint32_t LeaveScript(std::string_view name);
    void Advance(float) override;
    bool Registered(SceneMonsterHandle) const;
    std::size_t Pending() const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
