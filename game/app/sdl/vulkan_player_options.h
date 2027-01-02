#pragma once
#include "core/characters/player_display_settings.h"
#include "render/vulkan/render_preferences.h"
#include "ui/game/ui_i18n.h"
#include <functional>
#include <string>
#include <vector>

namespace pal4::portable {struct ChapterHost;}
namespace pal4::sdl_game {
// Adapts the shared settings draft to the SDL game's live, persisted owners.
// Audio callback applies both normalized mixer levels to all live channels.
class VulkanPlayerOptions final {
public:
    using ApplyAudio = std::function<void(float music,float sound)>;
    // Distance and scene scale apply live; FPS and filtering apply at startup.
    void ConfigureRendering(vulkan::RenderPreferences,std::function<void(vulkan::RenderPreferences)> save);
    void ConfigureVirtualPad(bool force,std::function<void(bool)> save);
    bool ForceVirtualPad() const noexcept { return force_virtual_pad_; }
    void ConfigureLanguage(portable::i18n::Locale locale,std::function<void(portable::i18n::Locale)> save);
    portable::i18n::Locale Language() const noexcept { return language_; }
    void SelectLanguage(portable::i18n::Locale locale);
    explicit VulkanPlayerOptions(portable::ChapterHost&,ApplyAudio audio={},std::string controller_backend={});
    // The launch profile is a default, not a persistent change to the player's choice.
    void PreferSmoothDetail(bool enabled) noexcept { prefer_smooth_detail_=enabled; }
    bool ReducedDetail() const noexcept;
    std::vector<portable::PlayerSettingOption> Read() const;
    void Apply(const std::vector<portable::PlayerSettingOption>&);
private:
    portable::ChapterHost& host_;
    ApplyAudio audio_;
    vulkan::RenderPreferences rendering_;
    std::function<void(vulkan::RenderPreferences)> save_rendering_;
    bool force_virtual_pad_{};
    std::function<void(bool)> save_virtual_pad_;
    portable::i18n::Locale language_{portable::i18n::Locale::ZhCn};
    std::function<void(portable::i18n::Locale)> save_language_;
    std::string controller_backend_;
    bool prefer_smooth_detail_{};
};
}
