#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include <stdexcept>
#include "ui/game/ui_overlay_caption.h"
namespace pal4::portable {
// Left/top/right/bottom. Image/text bounds and all clips are physical pixels.
// Caption bounds use their explicit UiOverlayCaption::Space. The animation
// owns its numeric positions, scaling and alpha; a backend never advances it.
using OverlayRectangle=std::array<float,4>;
struct OverlayDraw {
    enum class Kind {image,text,caption};
    Kind kind{};std::string resource,name,text;
    OverlayRectangle rectangle{},clip{};float alpha{1},scale{1};
    UiOverlayCaption caption{};
};
struct DrawOverlaySnapshot {
    std::vector<OverlayDraw> pending;
    std::map<std::string,std::uint64_t> rendered_images,rendered_fonts;
    std::uint64_t image_submissions{},text_submissions{},renders{};
    std::uint64_t caption_submissions{};
    std::map<std::string,std::uint64_t> rendered_captions;
};
// Immediate game overlay batches, independent of page layout/input. The owner
// flushes and clears at the original actor/UI/console boundaries. Render does
// not consume a batch; Clear also serves cancellation and exceptional exits.
class DrawOverlayView {
public:
    virtual ~DrawOverlayView()=default;
    virtual float FontLineSpacing(std::string_view font)=0;
    virtual std::array<float,2> ImageSize(std::string_view imageset,std::string_view image)=0;
    virtual float MeasureText(std::string_view font,std::string_view utf8,float scale)=0;
    virtual void Image(std::string_view imageset,std::string_view image,const OverlayRectangle&,const OverlayRectangle& clip,float alpha)=0;
    virtual void Text(std::string_view font,std::string_view utf8,const OverlayRectangle&,const OverlayRectangle& clip,float alpha,float scale)=0;
    virtual bool SupportsCaptions()const noexcept{return false;}
    // Zero means this legacy/recording adapter uses its caller's fixed extent.
    virtual std::array<unsigned,2> ViewportSize()const noexcept{return {};}
    virtual void Caption(UiOverlayCaption,const OverlayRectangle&,const OverlayRectangle&,float){throw std::logic_error("authored overlay captions unavailable");}
    virtual std::size_t Pending()const noexcept=0;
    virtual void Render()=0;
    virtual void Clear()noexcept=0;
    virtual DrawOverlaySnapshot Snapshot()const=0;
};
}
