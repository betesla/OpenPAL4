#pragma once
#include "ui/rmlui/views/original_image.h"
#include <optional>
#include <string>
namespace pal4::rmlui {
// Common premultiplied RGBA8 source for generated TGA sprites and original PNG crops.
std::optional<OriginalImagePixels> ReadUiTexture(const portable::UiReader&,const std::string& source);
}
