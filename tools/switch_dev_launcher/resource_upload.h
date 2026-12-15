#pragma once
#include "transfer_protocol.h"
#include "vulkan_shader_paths.h"

namespace pal4::dev {
inline std::string ResourceUploadTarget(UploadKind kind,std::string_view relative){
    for(auto rest=relative;;){
        const auto separator=rest.find('/');
        const auto part=rest.substr(0,separator);
        if(part.empty() || part=="." || part==".." || part.front()==' ' ||
           part.back()==' ' || part.back()=='.')
            throw std::runtime_error("invalid resource path component");
        for(const unsigned char c:part){
            if(c<32 || c==127 || std::string_view("\\:\"*?<>|").find(c)!=std::string_view::npos)
                throw std::runtime_error("invalid resource path character");
        }
        if(separator==rest.npos)break;
        rest.remove_prefix(separator+1);
    }
    const char* root=nullptr;
    switch(kind){
    case UploadKind::Shader:
        root=pal4::switch_game::shader_override_root.data();
        break;
    case UploadKind::Ui:root="sdmc:/switch/pal4-test/PAL4/ui/rmlui/";break;
    case UploadKind::Data:root="sdmc:/switch/pal4-test/PAL4/gamedata/";break;
    case UploadKind::Mod:root="sdmc:/switch/pal4-vulkan/mods/";break;
    case UploadKind::Pal4:root="sdmc:/switch/pal4-test/PAL4/";break;
    case UploadKind::Vulkan:root="sdmc:/switch/pal4-vulkan/";break;
    case UploadKind::Nro:throw std::runtime_error("NRO destination must be fixed");
    }
    return std::string(root)+std::string(relative);
}
}
