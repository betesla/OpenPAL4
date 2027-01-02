#pragma once
#include "../../core/base/performance_policy.h"
#include <cstddef>
#include <cstdint>

namespace pal4::vulkan {
// Preparation is optional. Leave at least half of the normal image cache
// for actors, animated materials and images encountered after entering play.
struct SceneTextureBudget {
    static constexpr std::uint64_t MiB=1024*1024;
    static constexpr std::uint64_t limit=128*MiB;
    static constexpr std::size_t entries=1024;
    static constexpr bool Admit(std::size_t count,std::uint64_t used,std::uint64_t bytes) noexcept {
        return count<entries && bytes && bytes<=4*MiB && used<=limit-bytes;
    }
    // A single slow panorama can keep an entire street out of view for over
    // 120 frames. This grace period never overrides a dead stamp or byte LRU.
    // A hidden HUD or a street of emitters can miss several hundred draws
    // between camera passes. Keep only small live sets warm.
    static constexpr unsigned Lifetime(bool lowMemory,bool scene,bool uiOrEffect=false,
                                       std::uint64_t residentBytes=0) noexcept {
        if(lowMemory)return 8;
        if(scene)return 900;
        constexpr auto limits=performance::policy;
        if(uiOrEffect && limits.warmTextureBytes && residentBytes<=limits.warmTextureBytes)
            return limits.warmTextureFrames;
        return 120;
    }
};
}
