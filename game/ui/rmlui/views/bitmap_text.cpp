#include "ui/rmlui/views/bitmap_text.h"
#include "ui/rmlui/views/original_image.h"
#include <cmath>
namespace pal4::rmlui {
std::string BitmapTextMarkup(const portable::BitmapFont& font,std::u32string_view text,float width,float height,unsigned horizontal,unsigned vertical){
    const auto layout=portable::LayoutBitmapText(font,text,width,height,horizontal,vertical);std::string result;
    for(const auto& placement:layout.glyphs){const auto& glyph=font.glyphs.at(placement.codepoint);result+="<img src=\""+OriginalImageUri(glyph.image)+"\" style=\"position:absolute;left:"+std::to_string(placement.x)+"dp;top:"+std::to_string(placement.y)+"dp;width:"+std::to_string(glyph.image.logical_width)+"dp;height:"+std::to_string(glyph.image.logical_height)+"dp;pointer-events:none;\"/>";}
    return result;
}
}
