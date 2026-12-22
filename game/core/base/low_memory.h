#pragma once
#include <cstdlib>

namespace pal4 {
// Process-wide startup policy: never change the allocation strategy mid-frame.
inline bool LowMemoryMode() noexcept {
    static const bool enabled = [] {
        const auto* value = std::getenv("PAL4_LOW_MEMORY");
        return value && value[0] == '1' && !value[1];
    }();
    return enabled;
}
}
