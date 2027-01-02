#pragma once
#include "core/characters/monster_combat_collector.h"
#include "core/characters/monster_combat_handoff.h"
#include "core/characters/monster_interaction.h"
#include "core/characters/monster_scene_actions.h"
#include "core/characters/monster_scene_skills.h"
#include <array>

namespace pal4::portable {
// Scene-owned composition of the original pursuit consumers. Construct before
// CreateActors(), Bind after it, and Unbind before CloseActors(). Borrowed
// script/state owners must remain live throughout that interval.
class MonsterSceneGameplay final : public IMonsterPursuitSceneServices {
public:
    MonsterSceneGameplay(MonsterSceneRuntime&,MonsterPlayerView&,const CollisionMesh&,
        IMonsterInteractionRuntime&,ArenaSkillState&,IMonsterCombatHandoffServices&,
        std::function<std::string()> arena,std::function<void(std::string_view)> observe_encounter={});
    void Bind();
    void Unbind();
    MonsterProximityActor ControlledActor() override;
    MonsterPursuitTarget Target(std::uint32_t) override;
    bool PlayerControlBusy() override;
    bool ProcessObjectInteraction(MonsterBehaviorManagerState&,std::uint32_t,std::uint32_t,float) override;
    void DispatchCombatPositions(std::uint32_t,float) override;
    void InitializeCombat(std::uint32_t,std::int32_t) override;
    void ClearHistoryRecord(std::uint32_t,std::uint32_t) override;
    void ProcessActionWithScript(std::uint32_t,float) override;
    void VisitArenaObjects(std::uint32_t) override;
private:
    MonsterSceneActor& Actor(std::uint32_t);
    void RequireBound() const;
    MonsterSceneRuntime& scene_;
    MonsterPlayerView& players_;
    const CollisionMesh& collision_;
    IMonsterInteractionRuntime& scripts_;
    MonsterSceneActionInteraction action_interaction_;
    MonsterSceneActions actions_;
    MonsterSceneSkills skills_;
    MonsterCombatHandoff handoff_;
    std::function<std::string()> arena_;
    std::function<void(std::string_view)> observe_encounter_;
    std::unique_ptr<MonsterCombatCollector> collector_;
    std::array<std::uint32_t,4> bound_identities_{};
};
}
