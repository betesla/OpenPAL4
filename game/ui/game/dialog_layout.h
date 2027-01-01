#pragma once
#include "ui/game/dialog_text.h"
#include "ui/game/dialog_typewriter.h"
#include <functional>
#include <string>
#include <span>
namespace pal4::portable {
struct DialogLayoutPart {
    std::size_t begin{},end{};
    float x{};
    unsigned line{};
    bool line_break{};
};
// Metrics are in original design pixels; UI engines supply their own font API.
struct DialogFontMetrics {
    std::function<float(std::u32string_view)> extent;
    std::function<std::size_t(std::u32string_view,float)> character_at_pixel;
    float line_spacing{};
};
std::u32string DecodeDialogUtf8(std::string_view text);
// Preserves strict decoding, adding caller identity without logging private text.
std::u32string DecodeDialogUtf8At(std::string_view text,std::string_view context);
std::string EncodeDialogUtf8(std::u32string_view text);
std::vector<DialogLayoutPart> LayoutDialogNodes(const DialogFontMetrics&,std::u32string_view,
    std::span<const DialogTextNode>,float wrap_width,bool scenario_breaks=false);
DialogPageLayout MakeDialogPage(std::span<const DialogLayoutPart>,std::uint32_t end);
std::vector<DialogPageLayout> PaginateDialogNodes(float line_spacing,
    std::span<const DialogLayoutPart>,std::uint32_t end,float height);
}
