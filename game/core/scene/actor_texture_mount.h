#pragma once
#include "core/resources/mounted_resource.h"
#include <optional>

namespace pal4::portable {
// A dictionary overlay has no authority over the model, motion or shadow.
// Requests stay beneath the actor's own directory, not the CPK-global basenames.
inline std::optional<std::vector<std::uint8_t>> MountedActorTexture(
        std::string_view package,std::string_view member){
    if(package!="palactor.cpk" || member.empty() || member.size()>201)return {};
    std::string path(member);
    for(char& c:path){
        if(c=='\\')c='/';
        else if(c>='A' && c<='Z')c=static_cast<char>(c+'a'-'A');
    }
    const auto slash=path.find('/');
    if(!slash || slash==path.npos || slash!=path.rfind('/') || path.size()<=slash+5 ||
       path.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-/.")!=path.npos ||
       path.find('.')!=path.size()-4 || (!path.ends_with(".dds") && !path.ends_with(".png")))return {};
    auto mounted=gameResources.open("actors/palactor/"+path);
    if(!mounted)return {};
    return mounted.bytes(32u<<20);
}
} // namespace pal4::portable
