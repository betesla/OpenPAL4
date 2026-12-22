#pragma once
#include "scene.h"
#include "../resources/texture_blocks.h"
#include <algorithm>

namespace pal4::portable {
// Limit *before* the decoded archive cache and the actor / renderer copies.
// UI and font assets do not use this path. Never reuse DDS blocks at a new size.
inline void CompactSceneTexture(Texture& image, unsigned limit) {
    if (!limit || !image.width || !image.height ||
        image.rgba.size() != std::size_t(image.width) * image.height * 4) return;
    while (std::max(image.width, image.height) > limit) {
        const unsigned w = (image.width + 1) / 2, h = (image.height + 1) / 2;
        std::vector<std::uint8_t> next(std::size_t(w) * h * 4);
        for (unsigned y = 0; y < h; ++y) {
            const auto* a = image.rgba.data() + std::size_t(y * 2) * image.width * 4;
            const auto* b = y * 2 + 1 < image.height ? a + image.width * 4 : a;
            for (unsigned x = 0; x < w; ++x) {
                const unsigned left = x * 8, right = left + (x * 2 + 1 < image.width ? 4 : 0);
                for (unsigned c = 0; c < 4; ++c)
                    next[(y * w + x) * 4 + c] =
                        (a[left+c] + a[right+c] + b[left+c] + b[right+c] + 2) / 4;
            }
        }
        if (image.blocks && image.blocks->compression != BlockCompression::bc1) image.alpha = true;
        image.blocks.reset();
        image.width = w;
        image.height = h;
        image.rgba = std::move(next);
    }
}
}
