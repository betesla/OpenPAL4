#pragma once

#include <cstdint>

namespace pal4::switch_game::bench {
// Main thread only. Count 3D scene compositions, not swaps: a route may
// also present movies, a loading screen or a held image between maps.
struct SceneViewTrace {
    std::uint64_t observed{}, mismatches{};
    bool Observe(std::int32_t x,std::int32_t y,std::uint32_t width,std::uint32_t height,
                 std::uint32_t targetWidth,std::uint32_t targetHeight) noexcept {
        ++observed;
        const bool native=x==0 && y==0 && width==1280 && height==720 &&
                          targetWidth==1280 && targetHeight==720;
        if(!native)++mismatches;
        return native;
    }
    bool Verified() const noexcept {return observed && !mismatches;}
};
inline SceneViewTrace sceneViews;
} // namespace pal4::switch_game::bench
