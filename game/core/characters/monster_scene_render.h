#pragma once
#include "core/characters/monster_scene_actor.h"
#include "core/scene/scene.h"
#include "core/characters/actor_renderer.h"
namespace pal4::portable {
class MonsterSceneRuntime;
class MonsterSceneGraphics;
// Call-local services for the shared original monster render dispatcher.
// Activity, visibility flags, animation and collision order stay in that dispatcher.
// The chapter supplies its geometry queue; services never create or flush one.
// Any submission observer must outlive that queue's deferred callbacks.
class MonsterSceneRenderServices final:public IMonsterSceneRenderServices {
public:
    MonsterSceneRenderServices(MonsterSceneRuntime&,MonsterSceneGraphics&,
        std::uint32_t camera,
        const Matrix& view_projection,std::array<float,3> eye,
        const ActorRenderOptions& options={});
    MonsterSceneRenderResult Render();
    bool FrustumTestSphere(SceneMonsterHandle,std::uint32_t,std::array<float,4>) override;
    void DrawClump(SceneMonsterHandle,std::uint32_t) override;
    std::uint32_t DrawCalls()const noexcept{return draws_;}
    std::uint32_t Triangles()const noexcept{return triangles_;}
private:
    MonsterSceneRuntime& scene_;
    MonsterSceneGraphics& graphics_;
    std::uint32_t camera_,draws_{},triangles_{};
    Matrix projection_;
    std::array<float,3> eye_;
    ActorRenderOptions options_;
};
}
