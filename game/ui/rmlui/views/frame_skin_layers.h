#pragma once
#include <RmlUi/Core.h>

namespace pal4::rmlui::detail {
// Converted skins contain corner images and containers for stretched edges.
// Retire both before rebuilding a frame at its runtime size. Named controls
// and the content span remain owned by the original document.
inline void ClearFrameSkinLayers(Rml::Element& frame) {
    for (int i=frame.GetNumChildren()-1;i>=0;--i) {
        auto* child=frame.GetChild(i);
        if(child->GetTagName()=="img" || child->IsClassSet("frame"))
            frame.RemoveChild(child);
    }
}
}
