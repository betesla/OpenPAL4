#pragma once
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/viewport.h"
#include <RmlUi/Core.h>

namespace pal4::rmlui::detail {
inline bool SourceFeedbackButton(Session& session,std::string_view page,std::string_view name){
    return !name.empty()&&session.Element(page,name).GetAttribute<Rml::String>("data-type","")=="OiramLook/Button";
}
// A disabled form control produces no RmlUi click event. Original PushButton
// nevertheless requests denial on left release over the disabled button.
inline bool DisabledFeedbackButton(Rml::Context& context,Session& session,std::string_view page,float x,float y){
    context.Update();const auto size=context.GetDimensions();const auto pixel=UiViewport(size.x,size.y).ToPixels(x,y);
    auto* target=context.GetElementAtPoint({pixel[0],pixel[1]});
    auto& document=session.Document(page);Rml::Element* source{};bool disabled{};
    for(auto* e=target;e;e=e->GetParentNode()){
        if(e==&document){disabled|=e->IsPseudoClassSet("disabled");break;}
        if(e->GetOwnerDocument()!=&document)return false;
        disabled|=e->IsPseudoClassSet("disabled");
        if(!source&&!e->GetAttribute<Rml::String>("data-name","").empty())source=e;
    }
    return source&&disabled&&source->GetAttribute<Rml::String>("data-type","")=="OiramLook/Button";
}
}
