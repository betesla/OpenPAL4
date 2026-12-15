#pragma once
#include "ui/rmlui/views/viewport.h"
#include "ui/game/control_page_view.h"
#include <windows.h>
#include <stdexcept>
namespace pal4::rmlui::test {
// ControlPageView geometry is in centered source pixels. Win32 messages carry
// physical client pixels. Convert at this boundary; never change game hit tests.
inline LPARAM SmokeSourcePoint(HWND window,float x,float y) {
    RECT client{};
    if(!GetClientRect(window,&client))throw std::runtime_error("smoke client rectangle unavailable");
    const auto point=UiViewport(client.right-client.left,client.bottom-client.top).ToPixels(x,y);
    return MAKELPARAM(short(point[0]),short(point[1]));
}
// A source-space alpha-edge pixel may disappear after rounding to a physical
// client pixel. Choose a hit that survives the same round trip as real input.
inline LPARAM SmokeControlPoint(HWND window,portable::ControlPageView& page,std::string_view control) {
    RECT client{};
    if(!GetClientRect(window,&client)||client.right<=0||client.bottom<=0)
        throw std::runtime_error("smoke control client rectangle unavailable");
    const UiViewport viewport(client.right,client.bottom);const auto rect=page.Rectangle(control);
    const auto probe=[&](float x,float y)->std::optional<LPARAM>{
        const auto pixels=viewport.ToPixels(x,y);const auto px=short(pixels[0]),py=short(pixels[1]);
        const auto source=viewport.ToSource(float(px),float(py));
        if(page.HitControl(source[0],source[1])==control)return MAKELPARAM(px,py);
        return {};
    };
    if(auto point=probe(rect[0]+rect[2]/2,rect[1]+rect[3]/2))return *point;
    for(float y=rect[1]+1;y<rect[1]+rect[3];y+=1)
        for(float x=rect[0]+1;x<rect[0]+rect[2];x+=1)
            if(auto point=probe(x,y))return *point;
    throw std::runtime_error("smoke control has no physical actionable pixel: "+std::string(control));
}
}
