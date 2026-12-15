#pragma once
#include "core/characters/player_display_settings.h"
#include <filesystem>
#include <functional>
#include <optional>

struct SDL_Window;
namespace pal4::sdl_game {
struct VulkanDisplayVsyncHooks {
    std::function<bool()> read;
    // Called at an idle frame boundary; false means the change failed.
    std::function<bool(bool)> apply;
};
struct VulkanDisplayApplyResult {
    bool success{},recovery_failed{};
    std::string message;
    portable::PlayerDisplaySettings actual;
};
class VulkanPlayerDisplaySettings {
public:
    VulkanPlayerDisplaySettings(SDL_Window*,std::filesystem::path privateSaveRoot,VulkanDisplayVsyncHooks);
    portable::PlayerDisplaySettings Current() const;
    std::vector<portable::PlayerMonitor> Monitors() const;
    std::vector<portable::PlayerDisplayMode> Modes(std::string_view monitor={}) const;
    std::optional<portable::PlayerDisplaySettings> Saved() const;
    // At an idle frame boundary. Commit persistence only after SDL and Vulkan
    // succeed; failure attempts to restore the original window and vsync.
    VulkanDisplayApplyResult Apply(const portable::PlayerDisplaySettings&,bool persist=true);
private:
    SDL_Window* window_{};std::filesystem::path config_;VulkanDisplayVsyncHooks vsync_;
};
}
