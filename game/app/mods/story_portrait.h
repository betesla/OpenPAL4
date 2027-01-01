#pragma once
#include "core/mods/story_dialogue.h"
#include "core/resources/mounted_resource.h"
#include "ui/game/dialog_portrait_override.h"
#include "ui/rmlui/views/original_image.h"
#include "core/scripting/script.h"

namespace pal4::mods {
inline void ShowStoryPortrait(portable::IScriptServices& services,int storyId,
                              const std::string& key,bool left){
    using namespace portable;
    auto file=gameResources.open("portraits/"+key+".png");
    story::Require(bool(file),"missing portrait "+key);
    auto bytes=file.bytes(8u<<20);
    auto [w,h]=story::PortraitSize({reinterpret_cast<const char*>(bytes.data()),bytes.size()});
    // Never let a malformed image reach the renderer outside the node's
    // fallback boundary. Decode with the actual UI codec, including CRC.
    static thread_local std::uint64_t serial{};
    std::string member="imagesets/modportrait/"+key+"_"+std::to_string(++serial)+".png";
    const float scale=std::min(1.f,420.f/h);
    UiImage image{member,0,0,w,h,w*scale,h*scale};
    (void)rmlui::ReadOriginalImage([&](std::string_view){return std::optional{bytes};},rmlui::OriginalImageUri(image));
    portraitPage={member,std::move(bytes)};
    ScopedPortrait scope(image);
    services.Invoke({123,storyId,{std::string("_mounted_portrait"),left}});
}
}
