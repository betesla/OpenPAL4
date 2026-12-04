#pragma once
#include "core/characters/property_action_task.h"
#include "core/combat/cast_property_action_task.h"
#include "core/combat/throw_property_action_task.h"
#include <cstdint>
#include <string_view>
namespace pal4::portable {
class CombatPropertyTerminal;
// Owns neither the original child image nor services. The caller supplies the
// real message/animation and router runtimes and retains them until Stop.
class CombatPropertyActionChild final {
public:
 enum class Kind {direct,cast,throwing};
 CombatPropertyActionChild(std::uint32_t child,Kind,CombatPropertyTerminal&,
   pal4::IPropertyActionTaskRuntime*,pal4::ICastPropertyActionRuntime*,pal4::IEventSubscriptionRuntime&,
   pal4::IThrowPropertyActionRuntime* = nullptr,pal4::IThrowPropertyTaskRuntime* = nullptr);
 void Start();void AnimationCommand(std::string_view);void Update(float);[[nodiscard]] bool Complete();void Stop(std::uint32_t frame_context);
private:
 std::uint32_t child_;Kind kind_;CombatPropertyTerminal& terminal_;pal4::IPropertyActionTaskRuntime* direct_;pal4::ICastPropertyActionRuntime* cast_;pal4::IEventSubscriptionRuntime& events_;pal4::IThrowPropertyActionRuntime* throwing_;pal4::IThrowPropertyTaskRuntime* projectile_;bool started_{};
};
}
