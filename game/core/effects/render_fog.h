#pragma once
#include <array>
#include <cstdint>
namespace pal4::portable {
enum class RenderFogMode { legacy_vertex,constant,exponential,exponential_squared,linear };
// Generic numeric device state. Parameters retain start/end/density/factor
// float bits; color is RGBA. No graphics API state identifiers or handles.
struct RenderFogRuntimeState {
    RenderFogMode mode{RenderFogMode::legacy_vertex};
    std::array<std::uint32_t,4> parameters{0,0x3f800000u,0,0};
    std::array<std::uint8_t,4> color{255,255,255,255};
    bool enabled{};
    bool operator==(const RenderFogRuntimeState&)const=default;
};
}
