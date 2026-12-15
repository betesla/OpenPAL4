#pragma once

#include "vulkan_logo_runtime.h"
#include "core/effects/screen_effect.h"

namespace Rml { class Context; }
namespace pal4::vulkan {
// These owners must be application-scoped. A chapter Media instance or
// chapter script wait queue expires as the defeated chapter retires.
struct VulkanLogoApplicationBindings {
    std::function<void(double)> processWaits;
    std::function<void(portable::ScriptToken)> completeScreenWait;
    std::function<bool()> moviePlaying;
    std::function<void(std::uint32_t)> drawMovie;
    std::function<void(std::uint32_t)> drawConsole;
    std::function<void(bool)> setMenuEvent;
};

class VulkanLogoApplicationServices final {
public:
    VulkanLogoApplicationServices(Rml::Context&, sdl_game::UiFrameService&,
        portable::IScriptContextServices&, VulkanLogoApplicationBindings);
    ~VulkanLogoApplicationServices();

    // Returned callbacks hold the shared implementation for the entire Logo
    // state lifetime. The context and application bindings must outlive it.
    VulkanLogoServices Bind() const;
    portable::ScreenEffectServices& Screen();

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
}
