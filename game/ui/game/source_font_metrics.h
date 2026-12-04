#pragma once
#include <cstddef>
#include <map>
#include <string_view>
namespace pal4::portable {
struct SourceGlyphMetric {float advance{},right{};};
// Converted source-font values, independent of the UI or font rasterizer.
struct SourceFontMetrics {
    int size{};float line_spacing{},baseline{};bool has_baseline{};
    std::map<char32_t,SourceGlyphMetric> glyphs;
    float TextExtent(std::u32string_view)const;
    float Advance(char32_t)const;
    std::size_t CharacterAtPixel(std::u32string_view,float)const;
};
SourceFontMetrics ParseSourceFontMetrics(std::string_view xml);
}
