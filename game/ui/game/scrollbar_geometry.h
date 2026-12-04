#pragma once
#include <algorithm>

// OIRAMLOOK updateThumb moves the skin-sized thumb; document/page affect travel,
// not its length (OLVertScrollbar 0x10121DB0, OLHorzScrollbar 0x10062230).
inline float OriginalScrollbarThumbLength(float track,float natural) {
    track=std::max(0.0f,track);
    return std::clamp(natural,0.0f,track);
}
