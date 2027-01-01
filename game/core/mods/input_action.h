#pragma once
#include <nlohmann/json.hpp>
#include <array>
#include <string>

namespace pal4::mods {
// Backend converts a single *physical* edge (not key repeat, not a synthetic
// mouse echo) into these coordinates. Binding order breaks overlaps.
template<class Match>
std::string ResolveAction(const nlohmann::json& bindings,bool keyboard,float x,float y,Match matches){
    if(!bindings.is_array() || bindings.size()>32)return {};
    for(const auto& b:bindings){
        if(keyboard){
            if(b.contains("key") && matches(b.at("key").get_ref<const std::string&>()))
                return b.at("id").get<std::string>();
        }else if(b.contains("touch")){
            const auto r=b.at("touch").get<std::array<float,4>>();
            if(x>=r[0] && y>=r[1] && x<r[0]+r[2] && y<r[1]+r[3])
                return b.at("id").get<std::string>();
        }
    }
    return {};
}
}
