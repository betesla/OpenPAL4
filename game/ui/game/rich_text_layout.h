#pragma once
#include "ui/game/dialog_layout.h"
#include <optional>
namespace pal4::portable {
struct RichTextImage {std::string set,name;float width{},height{};};
using RichFontResolver=std::function<const DialogFontMetrics&(std::string_view)>;
using RichImageResolver=std::function<RichTextImage(const std::string&,const std::string&)>;
struct RichTextRun {std::u32string text;bool bold{};std::optional<RichTextImage> image;float width{},height{};std::optional<std::uint32_t> color{};std::string font{};};
struct RichTextLine {std::vector<RichTextRun> runs;float height{},width{};};
// Shared OIRAMLOOK rich-text flow: fonts/images are supplied by the UI adapter.
// Stable prefix widths and the original two-character punctuation backtrack are
// preserved even when the resulting head contains fewer characters.
std::vector<RichTextLine> LayoutRichText(const std::u32string&,const DialogFontMetrics& normal,
    const DialogFontMetrics& bold,float width,bool scenario,const RichImageResolver&,
    std::optional<std::uint32_t> normal_color=std::nullopt,const RichFontResolver& fonts={});
}
