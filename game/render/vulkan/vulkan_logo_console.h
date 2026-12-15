#pragma once

#include "core/scripting/pal_console.h"

namespace Rml { class Context; }
namespace pal4::sdl_game { class UiFrameService; }

namespace pal4::vulkan {
// Input and command processing share this application-owned state. The
// renderer does not allocate or mutate command history.
class VulkanLogoConsole final {
public:
    VulkanLogoConsole(PalConsoleState&, Rml::Context&, sdl_game::UiFrameService&);
    void Render(std::uint32_t frame);

private:
    PalConsoleState& state_;
    Rml::Context& context_;
    sdl_game::UiFrameService& frames_;
};
}
