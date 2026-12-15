#pragma once

#include "core/session/logo_state.h"
#include "ui/game/dialog_assets.h"
#include <functional>

namespace pal4::portable { struct ChapterHost; class RenderBackend; }
namespace pal4::sdl_game { class ChapterSdlGlobalState; class RmlChapterMenu; class UiFrameService; }

namespace pal4::vulkan {
inline constexpr std::uint32_t kVulkanLogoObjectToken = 0x1000u;

// Composition services must belong to the application, since Logo survives
// retirement of the chapter that entered it.
struct VulkanLogoServices {
    std::function<void(double)> processWaits;
    std::function<void(float)> advanceScreenEffect;
    std::function<void(std::uint32_t)> drawScreenEffect;
    std::function<bool()> moviePlaying;
    std::function<void(std::uint32_t)> drawMovie;
    std::function<void(std::uint32_t)> drawConsole;
    std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)> publishUiEvent;
    std::function<void(std::string_view,std::int32_t,std::int32_t,std::int32_t,std::int32_t,
                       std::uint32_t,std::uint32_t,std::uint32_t)> drawVersion;
};

class IVulkanLogoRuntime : public portable::IChapterLogoRuntime {
public:
    virtual void PrepareFrame() = 0;
    virtual void PauseMusic(bool) = 0;
};

std::shared_ptr<IVulkanLogoRuntime> CreateVulkanLogoRuntime(
    portable::ChapterHost&, portable::RenderBackend&, portable::UiReader,
    sdl_game::ChapterSdlGlobalState&, sdl_game::RmlChapterMenu&, sdl_game::UiFrameService&,
    VulkanLogoServices);
}
