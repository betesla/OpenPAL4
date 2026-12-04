#pragma once

#include "game_save_thumbnail.h"
#include <algorithm>

namespace pal4 {
// The original preview uses integer sample strides and an opaque alpha channel.
inline void SampleSaveThumbnail(std::span<const std::uint8_t> source,
                                std::uint32_t width, std::uint32_t height,
                                std::size_t sourceStride, std::span<std::uint8_t> target,
                                std::size_t targetStride) {
    const auto stepX = width / GameSaveThumbnail::kWidth;
    const auto stepY = height / GameSaveThumbnail::kHeight;
    for (std::size_t y = 0; y < GameSaveThumbnail::kHeight; ++y) {
        for (std::size_t x = 0; x < GameSaveThumbnail::kWidth; ++x) {
            const auto input = y * stepY * sourceStride + x * stepX * 4;
            const auto output = y * targetStride + x * 4;
            std::copy_n(source.data() + input, 3, target.data() + output);
            target[output + 3] = 255;
        }
    }
}
}
