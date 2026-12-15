#pragma once
#include <algorithm>
#include <array>
#include <stdexcept>

namespace pal4::rmlui {
// The game-facing coordinate contract remains the centered 800x600 source
// space. Responsive documents can extend beyond it; never clamp UI input to
// that rectangle. Element placement itself belongs to RML/RCSS.
class UiViewport final {
public:
    UiViewport(int width,int height) {
        if(width<=0 || height<=0)throw std::invalid_argument("invalid UI viewport");
        scale_=std::min(width/800.f,height/600.f);
        origin_x_=(width-800.f*scale_)/2.f;
        origin_y_=(height-600.f*scale_)/2.f;
    }
    float Scale()const noexcept{return scale_;}
    std::array<float,2> ToPixels(float x,float y)const noexcept{return {origin_x_+x*scale_,origin_y_+y*scale_};}
    std::array<float,2> ToSource(float x,float y)const noexcept{return {(x-origin_x_)/scale_,(y-origin_y_)/scale_};}
    std::array<float,4> ToSourceRectangle(float x,float y,float width,float height)const noexcept{
        const auto p=ToSource(x,y);return {p[0],p[1],width/scale_,height/scale_};
    }
private:
    float scale_{},origin_x_{},origin_y_{};
};
}
