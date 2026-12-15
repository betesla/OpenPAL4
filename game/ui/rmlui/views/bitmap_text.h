#pragma once
#include "ui/game/bitmap_font.h"
namespace pal4::rmlui {
std::string BitmapTextMarkup(const portable::BitmapFont&,std::u32string_view,float width,float height,unsigned horizontal,unsigned vertical);
}
