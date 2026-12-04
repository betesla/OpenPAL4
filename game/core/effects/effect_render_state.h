#pragma once
#include <cstdint>
namespace pal4::portable {
enum class EffectBlendFactor {zero,one,source_color,inverse_source_color,source_alpha,inverse_source_alpha,destination_color,inverse_destination_color,destination_alpha,inverse_destination_alpha};
enum class EffectCullMode {none=1,clockwise=2,counter_clockwise=3};
struct EffectParticleLook {
    bool optimized{};
    float daylight{1.f};
    // Optional scene depth snapshot, sampled during this frame only.
    std::uint32_t scene_depth{};
    float near_plane{},far_plane{};
    float distance_radius{1200.f};
};
struct EffectRenderState {
    EffectBlendFactor source{EffectBlendFactor::source_alpha},destination{EffectBlendFactor::inverse_source_alpha};
    bool blend{true},depth_test{true},depth_write{};
    EffectCullMode cull{EffectCullMode::none};
    EffectParticleLook particle_look{};
};
}
