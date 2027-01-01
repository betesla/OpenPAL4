#pragma once
#include <algorithm>
namespace pal4::portable {
struct DisplayReport {
    unsigned requested{},mask{},active{};
    bool crop{},required{};
    const char* reason() const noexcept {
        if(!active)return "pending";
        if(active==requested || !requested)return "none";
        return mask&requested ? "allocation" : "unsupported";
    }
};
inline thread_local DisplayReport displayReport;
struct VideoRectangle {float x,y,width,height;};
inline VideoRectangle VideoBounds(float w,float h,int sourceWidth,int sourceHeight,bool preserve,bool crop){
    const float scale=crop?w/sourceWidth:std::min(w/sourceWidth,h/sourceHeight);
    const float width=crop?w:(preserve?sourceWidth*scale:w);
    const float height=(crop||preserve)?sourceHeight*scale:h;
    return {(w-width)*.5f,(h-height)*.5f,width,height};
}
}
