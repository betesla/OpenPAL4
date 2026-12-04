#pragma once
#include "ui/game/dialog_assets.h"
#include <map>
namespace pal4::portable {
struct BitmapGlyph {UiImage image;float offset_x{},offset_y{},advance{};};
struct BitmapFont {
    std::string name,definition,imageset,imageset_name;
    float native_width{},native_height{},height{},baseline{},line_spacing{};bool auto_scaled{};
    std::map<char32_t,BitmapGlyph> glyphs;
    float TextExtent(std::u32string_view text)const;
};
// Reads original Static .font / imageset definitions; no raster font fallback.
BitmapFont ReadBitmapFont(DialogAssets&,std::string_view member);
struct BitmapGlyphPlacement {char32_t codepoint{};float x{},y{};};
struct BitmapTextLayout {std::vector<BitmapGlyphPlacement> glyphs;unsigned lines{};float width{},height{};};
// Formatting uses source CEGUI enum values: Left/Right/Centre = 0/1/2,
// Top/Bottom/Centre = 0/1/2. Returned coordinates are original design pixels.
BitmapTextLayout LayoutBitmapText(const BitmapFont&,std::u32string_view,float width,float height,unsigned horizontal,unsigned vertical);
}
