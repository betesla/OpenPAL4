#pragma once
#include "paths.h"
#include <stdexcept>

namespace pal4::mods::scene_assets {
// Names are package-local, not CPK aliases or paths into another provider.
// The mount contract and the chapter loader must compute identical VFS keys.
inline bool scoped(std::string_view model) { return model.starts_with("asset:"); }
inline bool valid(std::string_view id) {
    return id.size()<=64 && portable_path(id) &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==id.npos;
}
inline std::string folder(std::string_view owner,std::string_view model) {
    if (!scoped(model) || !valid(model.substr(6)) || !portable_path(owner) || owner.find('/')!=owner.npos)
        throw std::invalid_argument("Invalid local actor ID");
    return "scene-assets/"+std::string(owner)+"/"+std::string(model.substr(6))+"/";
}
inline std::string animation(std::string_view clip) {
    if (!valid(clip)) throw std::invalid_argument("Invalid local clip name");
    return "clips/"+std::string(clip)+".anm";
}
inline std::string texture(std::string_view name) {
    auto id=fold(name);
    if (!valid(id)) throw std::invalid_argument("Invalid local texture name");
    return "textures/"+id+".png";
}
inline bool registered(std::string_view key) {
    return key.starts_with("vfs/scene-assets/") || key.starts_with("stream/scene-assets/");
}
inline bool owned(std::string_view key,std::string_view owner) {
    if (!registered(key) || !portable_path(key) || fold(key)!=key) return false;
    auto path=key.substr(key.find('/')+1).substr(std::string_view("scene-assets/").size());
    if (path.substr(0,path.find('/'))!=owner || path.find('/')==path.npos) return false;
    path.remove_prefix(owner.size()+1);
    auto slash=path.find('/');
    if (slash==path.npos || !valid(path.substr(0,slash))) return false;
    auto member=path.substr(slash+1);
    if (member=="model.dff") return true;
    if ((member.starts_with("clips/") && member.ends_with(".anm")) ||
        (member.starts_with("textures/") && (member.ends_with(".png") || member.ends_with(".dds")))) {
        member.remove_prefix(member.find('/')+1);
        return member.size()>4 && valid(member.substr(0,member.size()-4));
    }
    return false;
}
}
