#pragma once
#include <RmlUi/Core.h>
#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

namespace pal4::rmlui::detail {
// Dynamic controls can use local HD crops without changing source metrics.
inline std::string LayoutSprite(const Rml::Element& element,std::string attribute){
    for(char& c:attribute)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    auto path=element.GetAttribute<Rml::String>(attribute,"");
    constexpr std::string_view prefix="../skins/hd-";
    if(!path.starts_with(prefix) || !path.ends_with(".tga") ||
       path.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.",prefix.size())!=std::string::npos)
        return {};
    return path;
}

// Use the native atlas name as well as the crop: independent sheets may
// legitimately contain a sprite at the very same coordinates.
inline std::string HudSpriteKey(std::string_view uri){
    constexpr std::string_view prefix="pal4-ui:imagesets/";
    if(!uri.starts_with(prefix) || !uri.ends_with(",0"))return {};
    uri.remove_prefix(prefix.size());
    uri.remove_suffix(2);
    const auto split=uri.find(".png?");
    if(!split || split==uri.npos)return {};
    std::string key(uri.substr(0,split));
    for(char& c:key)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    key+='-';
    key.append(uri.substr(split+5));
    std::replace(key.begin(),key.end(),',','-');
    return key;
}

// A common parent can supply a whole roster to all slots, including copies
// created at runtime. Unknown crops continue to use the source image.
inline std::string HudSprite(const Rml::Element& element,std::string_view uri){
    const auto key=HudSpriteKey(uri);
    if(key.empty())return {};
    constexpr std::string_view leader="zhujiemian0-";
    if(key.starts_with(leader)){
        auto local=LayoutSprite(element,"data-hud-"+key.substr(leader.size()));
        if(!local.empty())return local;
    }
    const auto attr="data-hud-"+key;
    for(auto* node=&element;node;node=node->GetParentNode()){
        if(node->HasAttribute(attr))return LayoutSprite(*node,attr);
    }
    return {};
}
}
