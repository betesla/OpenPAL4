#pragma once
#include "core/characters/actor.h"
#include "core/scene/camera_render_object.h"
#include <cstdint>

namespace pal4::portable {
// Applies the real 662610 material-color traversal to original DFF metadata
// and the Scene draw colors consumed by portable renderers.
void ApplyCombatModelMaterial(Actor&,std::uint32_t packed_rgba);

// Owns the model's camera state. Only the empty-resource cleanup path is
// available; nonempty cameras, rasters or pipelines require their real owner.
class CombatModelCamera final {
public:
    [[nodiscard]] pal4::CameraRenderState& State() noexcept{return state_;}
    [[nodiscard]] const pal4::CameraRenderState& State() const noexcept{return state_;}
    void SetDimensions(std::uint32_t width,std::uint32_t height) noexcept{width_=width;height_=height;}
    [[nodiscard]] std::uint32_t Disable();
    [[nodiscard]] std::uint32_t Cleanup();
    [[nodiscard]] std::uint32_t Enabled() const noexcept{return enabled_;}
private:
    pal4::CameraRenderState state_{};
    std::uint32_t width_{},height_{},enabled_{};
};
}
