#pragma once
#include "core/combat/native_combat_message_children.h"
#include "core/characters/actor_render_state.h"
#include <functional>
namespace pal4 {
class NativeCombatSkillActorRegistry;class NativeCombatRosterTargets;class NativeCombatPropertyRuntime;
// Borrowed per-source Direct/Cast PropertyAction service. Its message children must
// retire before this service; all actor/effect/inventory owners outlive both.
class NativeCombatPropertyActionRuntime final:public INativeCombatMessageChildServices {
public:
    using Motion=std::function<void(std::uint32_t,std::uint32_t)>;
    using AttachEffect=std::function<ActorEffectHandle(std::uint32_t,std::string_view,std::string_view)>;
    NativeCombatPropertyActionRuntime(std::uint32_t,NativeCombatSkillActorRegistry&,NativeCombatRosterTargets&,
        NativeEffectSceneSession&,NativeScriptEventRouter&,NativeCombatMessageChildren&,NativeCombatPropertyRuntime&,Motion,AttachEffect = {});
    ~NativeCombatPropertyActionRuntime();
    void Begin(std::uint32_t)override;void Stop(std::uint32_t)override;
    void Tick(std::uint32_t)override;void Tick(std::uint32_t,float)override;bool Complete(std::uint32_t)override;
    void Command(std::uint32_t,std::string_view)override;
    void Effect(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override;
    std::size_t Subscriptions()const noexcept;
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
}
