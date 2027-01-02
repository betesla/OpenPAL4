#pragma once

#include "ui/game/ui_i18n.h"
#include <RmlUi/Core.h>
#include <stdexcept>
#include <string>
#include <string_view>

namespace pal4::rmlui::detail {

inline void ApplyRoleLevel(Rml::Element& owner,int level) {
    if(level<=0 || level>=100)level=0;
    const bool useLatin = !portable::i18n::IsCjkLocale(portable::i18n::ActiveLocale());
    Rml::ElementList parts;
    owner.QuerySelectorAll(parts,"[data-level-part]");
    if(useLatin){
        for(auto* part:parts)part->SetClass("level-active",false);
        Rml::Element* content{};
        for(int i=0;i<owner.GetNumChildren();++i){
            auto* child=owner.GetChild(i);
            if(child->IsClassSet("content")){content=child;break;}
        }
        if(content)content->SetInnerRML(std::to_string(level));
        return;
    }
    if(parts.empty() && !owner.IsClassSet("role-level") &&
        owner.GetAttribute<Rml::String>("data-type","")=="OiramLook/StaticText"){
        // Legacy stock conversion keeps the source control and its generic
        // content instead of importing the authored level template.
        Rml::Element* content{};
        for(int i=0;i<owner.GetNumChildren();++i){
            auto* child=owner.GetChild(i);
            if(child->IsClassSet("content")){content=child;break;}
        }
        if(content){
            constexpr std::string_view glyphs[]={"零","一","二","三","四","五","六","七","八","九","十"};
            std::string markup;
            const auto append=[&](int digit){
                markup+="<span style=\"display:block\">";markup+=glyphs[digit];markup+="</span>";
            };
            if(level>=10){append(level/10);append(10);}
            if(level<10 || level%10)append(level%10);
            content->SetInnerRML(markup);
            return;
        }
    }
    if(parts.size()!=20)throw std::runtime_error("role level template incomplete");
    for(auto* part:parts) {
        const auto kind=part->GetAttribute<Rml::String>("data-level-part","");
        const int digit=part->GetAttribute<int>("data-level-value",0);
        const bool active=kind=="tens" ? level>=10 && digit==level/10 :
            kind=="ten" ? level>=10 : digit==level%10 && (level<10 || level%10!=0);
        part->SetClass("level-active",active);
    }
}

}
