#pragma once
#include <RmlUi/Core.h>
#include <sstream>
#include <string_view>

namespace pal4::rmlui::detail {
// RML declares which geometry/presentation fields belong to the layout.
// Legacy requests remain available in source snapshots, while anchors, fixed
// skins and typography can be owned by ordinary RML/RCSS.
inline bool LayoutOwns(const Rml::Element& element,std::string_view property) {
    std::istringstream input(element.GetAttribute<Rml::String>("data-layout-owned",""));
    std::string token;
    while(input>>token)if(token==property)return true;
    return false;
}
// A source control may wrap its content, but it must never style another
// source control nested inside it. QuerySelector alone crosses that boundary.
inline Rml::Element* OwnedContent(Rml::Element& element) {
    for(int i=0;i<element.GetNumChildren();++i){
        auto* child=element.GetChild(i);
        if(!child->GetAttribute<Rml::String>("data-name","").empty())continue;
        if(child->IsClassSet("content"))return child;
        if(auto* content=OwnedContent(*child))return content;
    }
    return nullptr;
}
inline void SetGeometryProperty(Rml::Element& element,const char* property,float value) {
    if(LayoutOwns(element,property)){
        if(!element.HasAttribute(std::string("data-viewport-old-")+property))element.RemoveProperty(property);
    }
    else element.SetProperty(property,std::to_string(value)+"dp");
}
}
