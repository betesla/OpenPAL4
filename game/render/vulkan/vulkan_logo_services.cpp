#include "vulkan_logo_services.h"

#include "../../app/sdl/ui_frame_service.h"
#include "core/scripting/native_script_event_router.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
struct VulkanLogoApplicationServices::Impl {
    Rml::Context& context;
    sdl_game::UiFrameService& frames;
    portable::ScreenEffectServices screen;
    VulkanLogoApplicationBindings bindings;
    NativeScriptEventRouter uiEvents;
    std::uint32_t menuEventKey{};

    Impl(Rml::Context& context, sdl_game::UiFrameService& frames,
         portable::IScriptContextServices& script, VulkanLogoApplicationBindings bindings)
        : context(context), frames(frames), screen(script), bindings(std::move(bindings)) {
        const auto& owner = this->bindings;
        if (!owner.processWaits || !owner.completeScreenWait || !owner.moviePlaying ||
            !owner.drawMovie || !owner.drawConsole || !owner.setMenuEvent)
            throw std::invalid_argument("Logo requires application wait, media, console and menu owners");
        menuEventKey = uiEvents.Key("LogoMenuVisibility");
        (void)uiEvents.Subscribe(menuEventKey, 1u, [this](std::uint32_t visible) {
            this->bindings.setMenuEvent(visible != 0u);
        });
    }

    void AdvanceScreen(float elapsed) {
        for (const auto token : screen.Advance(elapsed)) bindings.completeScreenWait(token);
    }

    void DrawScreen() {
        const auto& fade = screen.State();
        if (!fade.active || fade.alpha <= 0.f) return;
        const auto alpha = static_cast<std::uint8_t>(std::clamp(std::lround(fade.alpha), 0l, 255l));
        const auto multiply = [alpha](std::uint8_t value) { return static_cast<std::uint8_t>((value * alpha + 127u) / 255u); };
        const Rml::ColourbPremultiplied color{multiply(fade.red), multiply(fade.green), multiply(fade.blue), alpha};
        const auto dimensions = context.GetDimensions();
        const auto width = static_cast<float>(dimensions.x), height = static_cast<float>(dimensions.y);
        frames.Draw([&] {
            auto& manager = context.GetRenderManager();
            manager.PrepareRender(dimensions);
            struct Reset { Rml::RenderManager& manager; ~Reset() { manager.ResetState(); } } reset{manager};
            Rml::Mesh mesh;
            mesh.vertices = {{{0.f, 0.f}, color, {}}, {{width, 0.f}, color, {}},
                             {{width, height}, color, {}}, {{0.f, height}, color, {}}};
            mesh.indices = {0, 1, 2, 0, 2, 3};
            auto geometry = manager.MakeGeometry(std::move(mesh));
            geometry.Render({});
        });
    }

    void DrawVersion(std::string_view text, std::int32_t x, std::int32_t y, std::int32_t width,
                     std::int32_t height, std::uint32_t mode, std::uint32_t packed, std::uint32_t flags) {
        if (mode != 1u || flags != 16u || width <= 0 || height <= 0)
            throw std::logic_error("Unsupported Logo version text parameters");
        const auto channel = [packed](unsigned offset) { return static_cast<std::uint8_t>(packed >> offset); };
        const auto alpha = channel(24u);
        const auto multiply = [alpha](std::uint8_t value) { return static_cast<std::uint8_t>((value * alpha + 127u) / 255u); };
        const Rml::ColourbPremultiplied color{multiply(channel(16u)), multiply(channel(8u)), multiply(channel(0u)), alpha};
        const auto dimensions = context.GetDimensions();
        auto* fonts = Rml::GetFontEngineInterface();
        constexpr int fontSize = 16;
        const auto face = fonts->GetFontFaceHandle("pal4-system", Rml::Style::FontStyle::Normal,
                                                   Rml::Style::FontWeight::Normal, fontSize);
        if (!face) throw std::runtime_error("Logo version font is unavailable");
        frames.Draw([&] {
            auto& manager = context.GetRenderManager();
            manager.PrepareRender(dimensions);
            struct Reset { Rml::RenderManager& manager; ~Reset() { manager.ResetState(); } } reset{manager};
            manager.SetScissorRegion(Rml::Rectanglei::FromPositionSize({x, y}, {width, height}));
            Rml::TexturedMeshList meshes;
            const Rml::TextShapingContext shaping{"en", Rml::Style::Direction::Ltr, Rml::Style::FontKerning::None, 0};
            fonts->GenerateString(manager, face, {}, Rml::String(text), {static_cast<float>(x), static_cast<float>(y + fontSize)},
                                  color, static_cast<float>(alpha) / 255.f, shaping, meshes);
            for (auto& item : meshes) {
                auto geometry = manager.MakeGeometry(std::move(item.mesh));
                geometry.Render({}, item.texture);
            }
        });
    }

    void PublishUi(std::uint32_t event, std::uint32_t first, std::uint32_t second) {
        if (second || !((event == LogoState::kOpenUIEvent && first == 1u) ||
                        (event == LogoState::kCloseUIEvent && first == 0u)))
            throw std::logic_error("Unsupported Logo UI event");
        (void)uiEvents.Dispatch(menuEventKey, first);
    }
};

VulkanLogoApplicationServices::VulkanLogoApplicationServices(Rml::Context& context, sdl_game::UiFrameService& frames,
    portable::IScriptContextServices& script, VulkanLogoApplicationBindings bindings)
    : impl_(std::make_shared<Impl>(context, frames, script, std::move(bindings))) {}
VulkanLogoApplicationServices::~VulkanLogoApplicationServices() = default;

VulkanLogoServices VulkanLogoApplicationServices::Bind() const {
    return {
        [owner = impl_](double elapsed) { owner->bindings.processWaits(elapsed); },
        [owner = impl_](float elapsed) { owner->AdvanceScreen(elapsed); },
        [owner = impl_](std::uint32_t) { owner->DrawScreen(); },
        [owner = impl_] { return owner->bindings.moviePlaying(); },
        [owner = impl_](std::uint32_t frame) { owner->bindings.drawMovie(frame); },
        [owner = impl_](std::uint32_t frame) { owner->bindings.drawConsole(frame); },
        [owner = impl_](auto event, auto first, auto second) { owner->PublishUi(event, first, second); },
        [owner = impl_](auto... values) { owner->DrawVersion(values...); }
    };
}

portable::ScreenEffectServices& VulkanLogoApplicationServices::Screen() { return impl_->screen; }
}
