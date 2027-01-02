#pragma once

#include <cmath>

namespace pal4 {
// Keep the original float distance, double fade and runtime conversion order.
// The emulation path can observe ConvertOpacity calls, so only the packed
// RGBA adapter with a fixed conversion policy may cache the brush.
template<class Convert>
int MinimapRevealOpacity(int dx,int dy,Convert convert) {
    const float distance=std::sqrt(static_cast<float>(dx*dx+dy*dy));
    if(distance>30.f)return -1;
    return distance>20.f ? convert((1.0-(static_cast<double>(distance)-20.0)*0.1)*253.0) : 253;
}
} // namespace pal4
