#include "save_thumbnail_png.h"
#include "thumbnail_pixels.h"
#include "lodepng.h"
#include <stdexcept>
#include <string>

namespace pal4::portable {
std::vector<std::uint8_t> EncodeSaveThumbnail(std::span<const std::uint8_t> sceneRgba) {
    constexpr unsigned width = 800, height = 600;
    if (sceneRgba.size() != width * height * 4u)
        throw std::invalid_argument("save thumbnail requires the last 800x600 scene frame");

    constexpr auto thumbWidth = GameSaveThumbnail::kWidth;
    constexpr auto thumbHeight = GameSaveThumbnail::kHeight;
    std::vector<std::uint8_t> pixels(thumbWidth * thumbHeight * 4u);
    SampleSaveThumbnail(sceneRgba, width, height, width * 4u, pixels, thumbWidth * 4u);
    std::vector<std::uint8_t> encoded;
    const auto error = lodepng::encode(encoded, pixels, thumbWidth, thumbHeight);
    if (error) throw std::runtime_error(std::string("save thumbnail PNG: ") + lodepng_error_text(error));
    return encoded;
}
}
