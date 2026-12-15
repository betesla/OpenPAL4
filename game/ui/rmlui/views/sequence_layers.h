#pragma once
#include <RmlUi/Core.h>
#include <stdexcept>

namespace pal4::rmlui::detail {
inline Rml::Element* OwnedSequenceLayer(Rml::Element& owner,const Rml::String& name){
    for(int i=0;i<owner.GetNumChildren();++i){auto* child=owner.GetChild(i);
        if(child->GetAttribute<Rml::String>("data-name","").empty()&&child->IsClassSet(name))return child;}
    return nullptr;
}
// RML may author complete replacement frames. Their source sequence supplies
// timing/index only; no URI-to-skin catalog or game-specific text rule is used.
inline bool SelectSequenceFrame(Rml::Element& layer,std::size_t frame){
    Rml::ElementList frames;layer.QuerySelectorAll(frames,"[data-sequence-frame]");
    if(frames.empty())return false;
    const auto value=std::to_string(frame);unsigned matches{};
    for(auto* image:frames)matches+=image->GetAttribute<Rml::String>("data-sequence-frame","")==value;
    if(matches!=1)throw std::invalid_argument("authored sequence frame must identify exactly one value");
    for(auto* image:frames)image->SetClass("sequence-frame-active",image->GetAttribute<Rml::String>("data-sequence-frame","")==value);
    return true;
}
}
