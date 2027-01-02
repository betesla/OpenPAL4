#pragma once
#include <RmlUi/Core.h>

namespace pal4::rmlui::detail {
// Older imported UI packs put the veil inside the centered 800x600 canvas.
// Move only the tinted sprite, not the panel, scroll bar or hit targets.
inline void ExpandLegacyTutorialBackdrop(Rml::ElementDocument& document) {
    auto* canvas=document.GetElementById("canvas");
    auto* viewport=document.GetElementById("viewport");
    if(!canvas || !viewport || canvas->GetParentNode()!=viewport ||
       canvas->IsClassSet("viewport-canvas"))return;
    auto* veil=canvas->QuerySelector("[data-name=Root] > [data-name=di]");
    if(!veil || veil->IsClassSet("fill-viewport") ||
       veil->HasAttribute("data-layout-owned"))return;
    auto* image=veil->QuerySelector("img.sprite.normal");
    if(!image || image->GetParentNode()!=veil)return;
    image->SetProperty("position","absolute");
    image->SetProperty("left","0");
    image->SetProperty("top","0");
    image->SetProperty("width","100%");
    image->SetProperty("height","100%");
    image->SetProperty("pointer-events","none");
    viewport->InsertBefore(veil->RemoveChild(image),canvas);
}
}
