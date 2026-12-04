#pragma once
#include "core/scene/arena_source.h"
#include "core/effects/atomic_distance.h"
#include "core/scene/scene_monster_instances.h"
#include "core/characters/monster_scene_registration.h"

namespace pal4::portable {
// All owners, including the graphics-owned distance instance, outlive this.
class MonsterSceneCollision final {
public:
    MonsterSceneCollision(ArenaSource&,SceneMonsterInstances&,SceneMonsterHandle,
        SceneCollision&,AtomicDistanceInstance&,std::uint32_t manager,bool script_enter=false);
    ~MonsterSceneCollision();
    MonsterSceneCollision(const MonsterSceneCollision&)=delete;
    MonsterSceneCollision& operator=(const MonsterSceneCollision&)=delete;
    void Register();
    void Sync();
    void Unregister();
    bool Registered() const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
