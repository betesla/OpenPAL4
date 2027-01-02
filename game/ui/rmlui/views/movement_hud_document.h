#pragma once
#include <RmlUi/Core.h>
#include <RmlUi/Core/ComputedValues.h>

namespace pal4::rmlui::detail {
// Suspension is deliberately narrower than ControlPage::SetPresented(false).
// Only the movement HUD can request it, never lists, dialogues or menus.
struct MovementHudDocument {
    Rml::Vector2i size{};
    Rml::String initialHint;
    bool suspended{};

    void Capture(Rml::ElementDocument& document) {
        initialHint.clear();
        if(auto* image=document.QuerySelector("[data-name=ImgJumpHint] .sprite.normal");
           image && image->GetTagName()=="img")
            initialHint=image->GetAttribute<Rml::String>("src","");
    }
    bool Reusable(Rml::Element& element) const {
        const auto& style=element.GetComputedValues();
        if(style.animation() || style.transition() ||
           !element.GetAttribute<Rml::String>("data-hover-sequence","").empty())return false;
        const auto sequence=element.GetAttribute<Rml::String>("data-sequence","");
        // Session owns playback across normal Close/Open. Only the authored
        // initial image has to be restored before the next Update.
        if(!sequence.empty() && (sequence!="tiaoyuetishi" || initialHint.empty() ||
           element.GetAttribute<Rml::String>("data-name","")!="ImgJumpHint"))return false;
        for(int i=0,n=element.GetNumChildren();i<n;++i)
            if(!Reusable(*element.GetChild(i)))return false;
        return true;
    }
};
} // namespace pal4::rmlui::detail
