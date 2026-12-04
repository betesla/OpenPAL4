#pragma once
#include "core/characters/monster_scene_actors.h"
#include "core/characters/monster_player_view.h"
#include "core/scene/world.h"

namespace pal4::portable {
class MonsterSceneRuntime;
// 顺序须由场景管理器提供；此组件不假设资源文件顺序等于原名称树顺序。
// 所有依赖必须比本对象活得更久。失败可能保留部分记录，不可重入。
class MonsterCombatCollector final {
public:
    MonsterCombatCollector(SceneMonsterInstances&,MonsterSceneActors&,MonsterPlayerView&,
                           const CollisionMesh&);
    MonsterCombatCollector(SceneMonsterInstances&,MonsterSceneActors&,MonsterPlayerView&,
                           const CollisionMesh&,std::vector<std::size_t> traversal_order);
    MonsterCombatCollector(MonsterSceneRuntime&,MonsterPlayerView&,const CollisionMesh&);
    ~MonsterCombatCollector();
    MonsterCombatCollector(const MonsterCombatCollector&)=delete;
    MonsterCombatCollector& operator=(const MonsterCombatCollector&)=delete;
    void Collect(std::size_t initiator);
    void CollectByManager(std::uint32_t manager);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
