#pragma once
#include "../../render/vulkan/render_preferences.h"
#include <filesystem>
#ifdef __SWITCH__
#include "../../../launcher/ports/switch/settings_commit.h"
#endif
#ifndef __ANDROID__
#include <fstream>
#include <stdexcept>
#include <string>
#endif

namespace pal4::vulkan {
// These options are local to the device, not carried in game saves. Read
// before device creation; changing them does not rebuild in-flight samplers.
#ifdef __ANDROID__
// Android's launcher and the game share one SharedPreferences file.
RenderPreferences LoadRenderPreferences(const std::filesystem::path&);
void SaveRenderPreferences(const std::filesystem::path&,RenderPreferences);
#else
inline RenderPreferences LoadRenderPreferencesOr(const std::filesystem::path& root,RenderPreferences fallback) {
    if(root.empty())return fallback;
#ifdef __SWITCH__
    std::ifstream file(switch_game::ReadSettingsPath(root/"pal4-render.cfg"));
#else
    std::ifstream file(root/"pal4-render.cfg");
#endif
    RenderPreferences value;
    std::string format;
    if(!(file>>format>>value.frameRateLimit>>value.anisotropy) || format!="PAL4Render1")return fallback;
    // Old PAL4Render1 files end after anisotropy or distance. Validate each
    // optional column independently so an invalid scale never resets distance.
    std::string distance;
    if(file>>distance && distance.size()==1 && distance[0]>='0' && distance[0]<='9')
        value.renderDistance=static_cast<std::uint32_t>(distance[0]-'0');
    std::string scale;
    if(file>>scale)value.renderScalePercent=ParseRenderScalePercent(scale).value_or(100u);
    return value.Normalized();
}
inline RenderPreferences LoadRenderPreferences(const std::filesystem::path& root) {
    return LoadRenderPreferencesOr(root,{});
}
inline void SaveRenderPreferences(const std::filesystem::path& root,RenderPreferences value) {
    if(root.empty())throw std::runtime_error("missing render settings directory");
    std::filesystem::create_directories(root);
    const auto path=root/"pal4-render.cfg";
    auto temp=path;temp+=".tmp";
    value=value.Normalized();
    std::ofstream file(temp,std::ios::trunc);
    file<<"PAL4Render1 "<<value.frameRateLimit<<' '<<value.anisotropy<<' '<<value.renderDistance
        <<' '<<value.renderScalePercent<<'\n';
    file.close();
    if(!file)throw std::runtime_error("cannot write render settings");
#ifdef __SWITCH__
    switch_game::CommitSettings(temp,path);
#else
    std::filesystem::rename(temp,path);
#endif
}
#endif
} // namespace pal4::vulkan
