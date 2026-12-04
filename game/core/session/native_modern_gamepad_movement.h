#pragma once
#include "core/session/modern_gamepad_input.h"
#include "core/characters/actor_control_discrete_movement.h"
#include <optional>
namespace pal4 {
class NativeCameraManagerOwner;
// Borrowed for one Scene frame, after the original interaction/jump gates.
// All temporary speed/mode/animation tuning is restored before frame teardown.
class NativeModernGamepadMovement final {
public:
    NativeModernGamepadMovement(const modern::Output*,NativeCameraManagerOwner&,IActorControlDiscreteMovementRuntime&);
    ~NativeModernGamepadMovement();
    bool OwnsCamera()const noexcept;
    std::optional<bool> Advance(std::uint32_t* component,std::uint32_t actor,float elapsed);
private:
    const modern::Output* input_;
    NativeCameraManagerOwner& cameras_;
    IActorControlDiscreteMovementRuntime& runtime_;
    std::uint32_t* animation_scale_{};
    std::uint32_t original_animation_scale_{};
    ActorControlMovementGlobals globals_{};
};
}
