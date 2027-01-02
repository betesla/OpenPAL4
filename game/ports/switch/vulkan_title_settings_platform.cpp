#include "../../app/sdl/vulkan_title_settings_platform.h"

namespace pal4::sdl_game {
namespace {

class SwitchTitleSettings final : public VulkanTitleSettingsPlatform {
public:
    explicit SwitchTitleSettings(bool vsync) : vsync_(vsync) {}
    bool SystemOwnsDisplay() const noexcept override { return true; }
    bool Vsync() const noexcept override { return vsync_; }
    // VI acquire and the bounded present worker already pace the producer.
    bool YieldAfterPresent() const noexcept override { return false; }
    std::string ControllerDescription() const override { return "Nintendo Switch 系统管理"; }
    portable::PlayerDisplaySettings Current() const override { return {}; }
    std::vector<portable::PlayerMonitor> Monitors() const override { return {}; }
    std::vector<portable::PlayerDisplayMode> Modes(std::string_view) const override { return {}; }
    std::string Restore() override { return {}; }
    std::optional<portable::PlayerDisplaySettings> Apply(const portable::PlayerDisplaySettings&) override {
        return {};
    }
private:
    bool vsync_;
};

}

std::unique_ptr<VulkanTitleSettingsPlatform> CreateVulkanTitleSettingsPlatform(
    SDL_Window*, const std::filesystem::path&, VulkanTitleDisplayStartup startup,
    VulkanTitleDisplayHooks) {
    return std::make_unique<SwitchTitleSettings>(!startup.uncapped);
}

}
