#pragma once
#include "core/scene/scene_npcs.h"
#include "core/scene/scene_objects.h"
#include "core/scene/scene_events.h"
#include "core/characters/pal_actor_control_game_event.h"
namespace pal4::portable {
class ActorController;
// 借用当前场景与提示服务；先销毁控制器再释放这些owner。
class SceneInteraction {
public:
    SceneInteraction(const ArenaResources&,SceneNpcs&,SceneObjects&,SceneEvents&,
        ISceneEventScripts&,pal4::IActorControlGameEventRuntime& hints,ActorController&,
        SceneNpcs::InteractionEligibility npc_eligibility);
    // Explicit shared state is for isolated callers that own the controller image.
    SceneInteraction(const ArenaResources&,SceneNpcs&,SceneObjects&,SceneEvents&,
        ISceneEventScripts&,pal4::IActorControlGameEventRuntime& hints,pal4::PalActorControlState&,
        SceneNpcs::InteractionEligibility npc_eligibility);
    ~SceneInteraction();
    SceneInteraction(const SceneInteraction&)=delete;
    SceneInteraction& operator=(const SceneInteraction&)=delete;
    // pressed为按键电平；只在按下沿搜索，释放沿清除原words20～22。
    bool Advance(bool pressed,bool blocked,Point3 position,float bind_radius,float world_radius,
        std::uint32_t actor_index,std::uint32_t roster_identity);
    // Uses the same priority as the secondary button without acquiring a target or running scripts.
    InteractionHint Preview(Point3 position,float bind_radius,std::uint32_t actor_index) const;
    void Reset(bool pressed=false);
    void WriteReport(std::ostream&) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
