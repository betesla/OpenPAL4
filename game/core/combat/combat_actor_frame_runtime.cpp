#include "core/combat/combat_actor_frame_runtime.h"
#include "core/combat/combat_actor_frame_stage.h"
#include "core/combat/combat_scene_render.h"
#include "core/combat/combat_stage_entry.h"
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct CombatActorFrameRuntime::Impl final : ICombatActorFrameServices {
    CombatStageEntry& stage;CombatSceneRender& render;
    Update players,monsters,tasks;CombatActorFrameStage stage_adapter;CombatActorFrameUpdate frame;
    Impl(CombatActorRegistry& registry,CombatStageEntry& s,CombatSceneRender& r,Update p,Update m,Update t)
        :stage(s),render(r),players(std::move(p)),monsters(std::move(m)),tasks(std::move(t)),
         stage_adapter(stage),frame(registry,stage_adapter,*this){
        if(!players || !monsters || !tasks)throw std::invalid_argument("Combat actor frame requires live activity and task owners");
        render.BindStageActors([this](const auto& visitor){stage.VisitPlayers(visitor);stage.VisitMonsters(visitor);});
    }
    ~Impl(){render.UnbindStageActors();}
    bool HasModel(std::uint32_t actor)override{
        if(!stage.HasWorld())return false;
        if(!render.HasActiveActor(actor))throw std::logic_error("Combat stage actor has no bound render model");
        return true;
    }
    void UpdateResource(std::uint32_t actor,float elapsed)override{render.UpdateActorResource(actor,elapsed);}
    void UpdateBounds(std::uint32_t actor)override{render.UpdateActorBounds(actor);}
    void UpdatePlayerActivities(float elapsed)override{players(elapsed);}
    void UpdateMonsterActivities(float elapsed)override{monsters(elapsed);}
    void UpdateTasks(float elapsed)override{tasks(elapsed);}
};
CombatActorFrameRuntime::CombatActorFrameRuntime(CombatActorRegistry& registry,CombatStageEntry& stage,
    CombatSceneRender& render,Update players,Update monsters,Update tasks)
    :impl_(std::make_unique<Impl>(registry,stage,render,std::move(players),std::move(monsters),std::move(tasks))){}
CombatActorFrameRuntime::~CombatActorFrameRuntime()=default;
void CombatActorFrameRuntime::Advance(float elapsed){
    impl_->render.BeginStageActorUpdate();
    impl_->frame.Update(elapsed);
}
}
