#pragma once
#include "ui/game/bitmap_font.h"
#include <functional>
namespace pal4::rmlui {
using BitmapGlyphSource=std::function<std::string(char32_t)>;
std::string BitmapTextMarkup(const portable::BitmapFont&,std::u32string_view,float width,float height,
                             unsigned horizontal,unsigned vertical,const BitmapGlyphSource& source={});
}
