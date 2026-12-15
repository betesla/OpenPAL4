#pragma once
#include "ui/game/dialog_layout.h"
namespace pal4::rmlui {
// Design-pixel metrics, independent of viewport density. The render adapter
// uses the same family and point size with dp scaling for presentation.
float OriginalFontBaseline(std::span<const std::uint8_t> font,int size);
portable::DialogFontMetrics FontMetrics(const std::string& family,int size,std::span<const std::uint8_t> original_font={});
}
