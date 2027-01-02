#pragma once
#include "ui/rmlui/mobile_ui.h"
#include <RmlUi/Core/Element.h>

namespace pal4::rmlui::detail {
// The slot screens and frameToolbar all use the same close sprite, nested
// in different bottom-right decorations. Anchor to the decoration, not the
// 800x600 design canvas. This also works with previously imported layouts.
inline void ConfigureCornerClose(Rml::Element& button){
    if(!MobileUiEnabled())return;
    // The frame artwork already contains a cross about 26dp from each
    // edge. Keep it covered by every sprite state. Only the hit region
    // extends all the way to the corner and towards the last page tab.
    constexpr auto target="68dp";
    constexpr auto icon="48dp";
    constexpr auto offset="15dp"; // 5dp outer margin; center 29dp from the edge
    button.SetProperty("left","auto");
    button.SetProperty("top","auto");
    button.SetProperty("right","0dp");
    button.SetProperty("bottom","0dp");
    button.SetProperty("width",target);
    button.SetProperty("height",target);
    for(int i=0;i<button.GetNumChildren();++i){
        auto* layer=button.GetChild(i);
        if(!layer->IsClassSet("sprite"))continue;
        layer->SetProperty("left",offset);
        layer->SetProperty("top",offset);
        layer->SetProperty("width",icon);
        layer->SetProperty("height",icon);
    }
}
} // namespace pal4::rmlui::detail
