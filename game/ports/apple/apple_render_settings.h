#pragma once
#include "../../../launcher/ports/apple/apple_launcher.h"
#include "../../app/sdl/render_preference_store.h"

namespace pal4::apple {
inline void SetRendering(AppleGameSettings& settings, vulkan::RenderPreferences requested) {
    const auto value = requested.Normalized();
    settings.fpsLimit = static_cast<int>(value.frameRateLimit);
    settings.anisotropy = static_cast<int>(value.anisotropy);
    settings.renderDistance = static_cast<int>(value.renderDistance);
    settings.renderScalePercent = static_cast<int>(value.renderScalePercent);
}

// Explicit macOS CLI launches bypass the launcher and can use private test roots.
inline vulkan::RenderPreferences LoadRendering(const std::filesystem::path& root) {
    if (!appleSettings.active) return vulkan::LoadRenderPreferences(root);
    return vulkan::RenderPreferences{
        static_cast<std::uint32_t>(appleSettings.fpsLimit),
        static_cast<std::uint32_t>(appleSettings.anisotropy),
        static_cast<std::uint32_t>(appleSettings.renderDistance),
        static_cast<std::uint32_t>(appleSettings.renderScalePercent)
    }.Normalized();
}

inline void SaveRendering(const std::filesystem::path& root, vulkan::RenderPreferences requested) {
    if (!appleSettings.active) return vulkan::SaveRenderPreferences(root, requested);
    SetRendering(appleSettings, requested);
    SaveRenderSettings();
}
} // namespace pal4::apple
