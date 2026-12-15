#pragma once
#include "ui/game/dialog_assets.h"
#include <stdexcept>
namespace pal4::rmlui {
inline std::string OriginalImageUri(const portable::UiImage& image,bool mirrored=false){
    if(image.member.empty() || image.member.front()=='/' || image.member.find("..")!=std::string::npos ||
        image.member.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_/.-")!=std::string::npos ||
        image.x<0 || image.y<0 || image.width<=0 || image.height<=0)throw std::invalid_argument("invalid original image crop");
    return "pal4-ui:"+image.member+"?"+std::to_string(image.x)+","+std::to_string(image.y)+","+
        std::to_string(image.width)+","+std::to_string(image.height)+","+(mirrored?"1":"0");
}
// Dialogue panel only: preserve the original crop/mirror and fade both horizontal ends.
inline std::string DialogueBackgroundUri(const portable::UiImage& image,bool mirrored=false){
    return OriginalImageUri(image,mirrored)+",1";
}
struct OriginalImagePixels {unsigned width{},height{};std::vector<std::uint8_t> rgba;};
// Decode on demand through the existing packed-resource reader. Returned pixels
// are premultiplied for RmlUi; no exported portrait files or persistent cache.
// Normalized window coordinates; the original texture mask treats alpha<0.1
// as transparent (25/255 rejects, 26/255 accepts).
bool OriginalImageAlphaHit(const OriginalImagePixels&,float x,float y) noexcept;
OriginalImagePixels ReadOriginalImage(const portable::UiReader&,std::string_view uri);
}
