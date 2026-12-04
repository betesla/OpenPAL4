#include "core/saves/game_save_thumbnail.h"

#include "thumbnail_pixels.h"
#include <string>

namespace pal4 {

std::uint8_t GameSaveThumbnail::Capture(
    const std::int32_t slot, IGameSaveThumbnailRuntime& runtime) {
    const auto first_manager = runtime.PackedFileManager();
    runtime.ProcessPackedFile3(first_manager);
    const auto image = runtime.CreateImage(kWidth, kHeight, kDepth);
    runtime.AllocateImagePixels(image);

    const auto ui = runtime.UiFrameManager();
    const auto source = runtime.FrameBuffer(ui + kFrameBufferOffset);
    const auto destination = runtime.ImageBuffer(image);
    SampleSaveThumbnail(source.pixels, source.width, source.height, source.stride,
                        destination.pixels, destination.stride);

    const auto filename = "save\\" + std::to_string(slot) + ".png";
    runtime.DeleteFile(filename);
    runtime.SaveImage(image, filename);
    const auto dictionary = runtime.TextureDictionary();
    runtime.RemoveTextureByCrc32(dictionary, filename);
    runtime.DestroyImage(image);
    const auto second_manager = runtime.PackedFileManager();
    runtime.ProcessPackedFile4(second_manager);
    return 1u;
}

}  // namespace pal4
