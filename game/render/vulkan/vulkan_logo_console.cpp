#include "vulkan_logo_console.h"

#include "../../app/sdl/ui_frame_service.h"
#include "core/base/gbk.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
namespace {
constexpr std::uint32_t consoleToken = 0x1000u;
constexpr std::uint32_t fontManagerToken = 1u;
using Rectangle = std::array<std::int32_t, 4>;

Rml::ColourbPremultiplied Premultiply(std::array<std::uint8_t, 4> color) {
    const auto alpha = color[3];
    for (std::size_t channel = 0; channel < 3; ++channel)
        color[channel] = static_cast<std::uint8_t>((color[channel] * alpha + 127u) / 255u);
    return {color[0], color[1], color[2], alpha};
}

class RenderRuntime final : public IPalConsoleRenderRuntime {
public:
    RenderRuntime(const PalConsoleState& state, Rml::RenderManager& manager)
        : state_(state), manager_(manager) {}

    void DrawFilledRectangle(std::uint32_t, const Rectangle& box,
                             const std::array<std::uint8_t, 4>& rgba) override {
        const float left = static_cast<float>(box[0]), top = static_cast<float>(box[1]);
        const float right = left + static_cast<float>(box[2]), bottom = top + static_cast<float>(box[3]);
        if (right <= left || bottom <= top) return;
        const auto color = Premultiply(rgba);
        Rml::Mesh mesh;
        mesh.vertices = {{{left, top}, color, {}}, {{right, top}, color, {}},
                         {{right, bottom}, color, {}}, {{left, bottom}, color, {}}};
        mesh.indices = {0, 1, 2, 0, 2, 3};
        auto geometry = manager_.MakeGeometry(std::move(mesh));
        geometry.Render({});
    }

    std::uint32_t GetFontManager() override { return fontManagerToken; }

    void DrawFontRectangle(std::uint32_t owner, std::uint32_t address, const Rectangle& box,
                           std::uint32_t alignment, std::uint32_t argb, std::uint32_t flags) override {
        if (owner != fontManagerToken || alignment != 1u || (flags != 0u && flags != 8u))
            throw std::logic_error("unsupported Logo console font command");
        const auto bytes = Text(address);
        if (bytes.empty() || box[0] >= box[2] || box[1] >= box[3]) return;
        const auto text = portable::DecodeGbk(bytes);
        auto* fonts = Rml::GetFontEngineInterface();
        const auto face = fonts->GetFontFaceHandle("pal4-system", Rml::Style::FontStyle::Normal,
                                                   Rml::Style::FontWeight::Normal, 16);
        if (!face) throw std::runtime_error("Logo console font is unavailable");
        const auto channel = [argb](unsigned shift) { return static_cast<std::uint8_t>(argb >> shift); };
        const auto rgba = Premultiply({channel(16u), channel(8u), channel(0u), channel(24u)});
        manager_.SetScissorRegion(Rml::Rectanglei::FromCorners({box[0], box[1]}, {box[2], box[3]}));
        Rml::TexturedMeshList meshes;
        const Rml::TextShapingContext shaping{"zh", Rml::Style::Direction::Ltr, Rml::Style::FontKerning::None, 0};
        const auto baseline = static_cast<float>(std::min(box[1] + 16, box[3]));
        fonts->GenerateString(manager_, face, {}, text, {static_cast<float>(box[0]), baseline}, rgba,
                              static_cast<float>(channel(24u)) / 255.f, shaping, meshes);
        for (auto& item : meshes) {
            auto geometry = manager_.MakeGeometry(std::move(item.mesh));
            geometry.Render({}, item.texture);
        }
    }

    std::uint32_t StringLength(std::uint32_t address) override { return static_cast<std::uint32_t>(Text(address).size()); }

private:
    std::string_view Text(std::uint32_t address) const {
        if (address < consoleToken) throw std::out_of_range("Logo console string address");
        const auto offset = address - consoleToken;
        const auto& bytes = state_.Bytes();
        if (offset >= bytes.size()) throw std::out_of_range("Logo console string offset");
        const auto begin = bytes.begin() + offset;
        const auto limit = begin + std::min<std::size_t>(100u, bytes.size() - offset);
        const auto end = std::find(begin, limit, std::uint8_t{});
        return {reinterpret_cast<const char*>(&*begin), static_cast<std::size_t>(end - begin)};
    }

    const PalConsoleState& state_;
    Rml::RenderManager& manager_;
};
}

VulkanLogoConsole::VulkanLogoConsole(PalConsoleState& state, Rml::Context& context, sdl_game::UiFrameService& frames)
    : state_(state), context_(context), frames_(frames) {}

void VulkanLogoConsole::Render(std::uint32_t frame) {
    if (!frame) throw std::invalid_argument("Logo console requires an active frame");
    if (!state_.ReadDword(0u)) return;
    frames_.Draw([&] {
        auto& manager = context_.GetRenderManager();
        manager.PrepareRender(context_.GetDimensions());
        struct Reset { Rml::RenderManager& manager; ~Reset() { manager.ResetState(); } } reset{manager};
        RenderRuntime runtime(state_, manager);
        PalConsole::Render(consoleToken, frame, state_, runtime);
    });
}
}
