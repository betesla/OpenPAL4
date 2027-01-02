#pragma once

#include "core/characters/monster_object_interaction_callback.h"
#include "core/characters/monster_scene_runtime.h"

namespace pal4::portable {

class MonsterSceneActionInteraction final : public IMonsterObjectInteractionRuntime {
public:
    MonsterSceneActionInteraction(MonsterSceneRuntime&,const CollisionMesh&,
        std::function<double(std::uint32_t)> target_height);
    MonsterInteractionContext Context(std::uint32_t) override;
    MonsterInteractionObject Candidate(std::uint32_t) override;
    double TargetDoubleProperty(std::uint32_t) override;
    double PlanarDistance(float,float) override;
    float InteractionRadius(std::uint32_t) override;
    std::uint32_t CollisionClump() override;
    bool CollisionBlocked(const std::array<float,6>&,std::uint32_t) override;
    void EnterPursuit(std::uint32_t,std::uint32_t) override;
private:
    MonsterSceneActor& Actor(std::uint32_t);
    MonsterSceneRuntime& scene_;
    const CollisionMesh& collision_;
    std::function<double(std::uint32_t)> target_height_;
    MonsterSceneActor* context_{};
};

// The scene, its actors and the interaction services must outlive this adapter.
// The interaction runtime supplies the actual player, geometry and pursuit
// entry owners; no synthetic collision or target data is supplied here.
class MonsterSceneActions final {
public:
    MonsterSceneActions(MonsterSceneRuntime&, IMonsterObjectInteractionRuntime&);
    void ProcessActionWithScript(std::uint32_t manager);
    void ClearHistoryRecord(std::uint32_t manager,std::uint32_t record);
private:
    MonsterSceneRuntime& scene_;
    IMonsterObjectInteractionRuntime& interaction_;
};

} // namespace pal4::portable
