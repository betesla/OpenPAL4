#pragma once

#include "layout_ownership.h"
#include <RmlUi/Core.h>
#include <string_view>

namespace pal4::rmlui::detail {

inline bool UsesSourceRolePortrait(Rml::Element& owner,std::string_view name,unsigned value) {
    if(value>3 || name.size()!=10 || !name.starts_with("RolePanel") ||
        name.back()<'1' || name.back()>'4' || LayoutOwns(owner,"image") ||
        owner.GetAttribute<Rml::String>("data-type","")!="OiramLook/StaticImage" ||
        owner.QuerySelector("[data-variant]"))return false;
    for(int i=0;i<owner.GetNumChildren();++i){
        const auto* child=owner.GetChild(i);
        if(child->GetTagName()=="img" && child->IsClassSet("sprite") && child->IsClassSet("normal"))
            return true;
    }
    return false;
}

}