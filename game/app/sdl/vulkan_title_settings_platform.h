#pragma once

#include "core/characters/player_display_settings.h"
#include <filesystem>
#include <functional>
#include <memory>

struct SDL_Window;

namespace pal4::sdl_game {

struct VulkanTitleDisplayStartup {
    bool hidden{}, fullscreen{}, uncapped{};
    std::optional<int> width, height;
    bool testDisplay{};
};

struct VulkanTitleDisplayHooks {
    std::function<void(bool uncapped)> setUncapped;
    std::function<void()> resize;
};

class VulkanTitleSettingsPlatform {
public:
    virtual ~VulkanTitleSettingsPlatform() = default;
    virtual bool SystemOwnsDisplay() const noexcept = 0;
    virtual bool Vsync() const noexcept = 0;
    // Some native presentation queues already provide back-pressure.
    virtual bool YieldAfterPresent() const noexcept { return Vsync(); }
    virtual std::string ControllerDescription() const = 0;
    virtual portable::PlayerDisplaySettings Current() const = 0;
    virtual std::vector<portable::PlayerMonitor> Monitors() const = 0;
    virtual std::vector<portable::PlayerDisplayMode> Modes(std::string_view monitor) const = 0;
    virtual std::string Restore() = 0;
    // Empty means the request did not change the platform's display state.
    virtual std::optional<portable::PlayerDisplaySettings> Apply(
        const portable::PlayerDisplaySettings&) = 0;
};

std::unique_ptr<VulkanTitleSettingsPlatform> CreateVulkanTitleSettingsPlatform(
    SDL_Window*, const std::filesystem::path& privateSaveRoot,
    VulkanTitleDisplayStartup, VulkanTitleDisplayHooks);

}
