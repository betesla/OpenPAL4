#pragma once
#include "gpu.h"
#include <stdexcept>
#include <string>

// Independent integer reference. Alpha is a per-submit nonce: the warm and
// rejected-update draws must not pass by reusing the preceding readback.
inline std::string verify(const Pixels& pixels, unsigned level, unsigned frame) {
    std::string rgb;
    for (unsigned y = 0; y < extent; ++y) {
        for (unsigned x = 0; x < extent; ++x) {
            const unsigned offset = 4 * (y * extent + x);
            const bool seam = x % 8 == 0 || y % 8 == 0;
            const unsigned shade = ((x / 8 + y / 8) & 1) * 28;
            const unsigned water = level ? (x * level + y * 3) % 129 : 0;
            const unsigned highlight = ((seam ? 31 : 75) + water) / 4;
            const unsigned base[] = {seam ? 65 : 156 + shade, seam ? 60 : 144 + shade, seam ? 56 : 128 + shade};
            for (unsigned c = 0; c < 3; ++c) {
                const unsigned expected = base[c] * (255 - water / 2) / 255 + highlight;
                if (pixels[offset+c] != expected)
                    throw std::runtime_error("pixel mismatch at byte " + std::to_string(offset+c));
                rgb.push_back(static_cast<char>(pixels[offset+c]));
            }
            if (pixels[offset+3] != frame) throw std::runtime_error("stale GPU readback");
        }
    }
    return rgb;
}
