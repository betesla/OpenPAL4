#pragma once
#include "core/characters/actor_resource_pose.h"
#include "core/characters/actor_shadow_binding.h"
#include <memory>
#include <string_view>

namespace pal4::portable {
class ArenaSource;class RenderBackend;class RenderDevice;class SceneWorldRenderer;
// Canonical Combat model resource. Construct before animation selection;
// actor, backend, source and world owners outlive the corresponding borrows.
class CombatActorResource final {
public:
    CombatActorResource(const Actor&,std::shared_ptr<ActorRenderer>,ActorRootConsumer,std::uint32_t identity);
    ~CombatActorResource();
    CombatActorResource(const CombatActorResource&)=delete;
    CombatActorResource& operator=(const CombatActorResource&)=delete;
    void BindWorld(RenderBackend&,ArenaSource&,std::string_view model,
                   std::shared_ptr<SceneWorldRenderer>,ActorShadowIdentities,bool load_shadow=true);
    void SetPosition(std::array<float,3>);
    void SetRotation(std::array<float,3>);
    void SetScale(std::array<float,3>);
    void ResetTransform();
    void EnableShadow(bool);
    void Update(float);
    bool RenderBody(RenderDevice&,const std::function<void()>&);
    bool RenderComponents(RenderDevice&,const ShadowGroundSettings&,ShadowProjectionStats&);
    bool HasShadow()const noexcept;
    void UnbindWorld();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
