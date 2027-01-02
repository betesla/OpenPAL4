#include "adaptive_renderer.h"
#include "ui/rmlui/views/menu_views.h"
#include "ui/rmlui/views/viewport.h"
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void CheckLoading(Rml::Context& context, const std::string& root) {
    auto loading = pal4::rmlui::CreateLoadingView(context, root);
    auto control = [&](const std::string& name) {
        auto* node = context.GetDocument(0)->QuerySelector("[data-name=\"" + name + "\"]");
        if (!node || !node->IsVisible()) throw std::runtime_error("Missing loading control " + name);
        return node;
    };
    const auto near = [](float value, float expected) { return std::abs(value - expected) <= 1.f; };
    // Resize one live page. The full backdrop grows in both directions while
    // the light, mask and animated runner stay on the original progress track.
    for (const auto size : {Rml::Vector2i{800,600}, Rml::Vector2i{1600,900}, Rml::Vector2i{1890,810},
                            Rml::Vector2i{576,768}, Rml::Vector2i{432,768}, Rml::Vector2i{3840,2160},
                            Rml::Vector2i{800,600}}) {
        context.SetDimensions(size);
        const pal4::rmlui::UiViewport viewport(size.x, size.y);
        const auto scale = viewport.Scale();
        const auto check = [&](const char* name, float x, float y, float width, float height) {
            auto* element = control(name);
            const auto at = element->GetAbsoluteOffset(Rml::BoxArea::Border);
            const auto box = element->GetBox().GetSize(Rml::BoxArea::Border);
            const auto point = viewport.ToPixels(x, y);
            if (!near(at.x, point[0]) || !near(at.y, point[1]) ||
                !near(box.x, width * scale) || !near(box.y, height * scale))
                throw std::runtime_error(std::string("Unexpected loading geometry for ") + name);
        };
        for (float progress : {0.f, .4f, 1.f}) {
            loading->Draw(progress, 0.f);
            auto* image = control("AitherLoadingBackdrop")->QuerySelector("img");
            if (!image || !image->IsVisible()) throw std::runtime_error("Missing loading backdrop");
            const auto at = image->GetAbsoluteOffset(Rml::BoxArea::Border);
            const auto box = image->GetBox().GetSize(Rml::BoxArea::Border);
            if (!near(at.x, -6 * scale) || !near(at.y, -6 * scale) ||
                !near(at.x + box.x, size.x + 6 * scale) || !near(at.y + box.y, size.y + 6 * scale))
                throw std::runtime_error("Loading backdrop did not follow the viewport");
            check("blank", 251, 509, 298, 24);
            check("blanklightfull", 251, 509, 298, 24);
            check("ImgMask", 271 + 258 * progress, 514, 258 * (1 - progress), 12);
            check("ImgPoser", 241 + 258 * progress, 460, 85, 85);
        }
    }
    // Walk one complete sequence even though the game normally presents
    // only three loading frames. Exactly one authored sprite should draw.
    unsigned frame = 0;
    for (float dt : {0.f, .16f, .16f, .1f, .1f}) {
        loading->Draw(.4f, dt);
        for (unsigned i = 0; i < 4; ++i) {
            auto* sprite = control("ImgPoser")->QuerySelector("[data-sequence-frame=\"" + std::to_string(i) + "\"]");
            if (!sprite || sprite->IsVisible() != (i == frame))
                throw std::runtime_error("Loading animation lost the native frame timing");
        }
        frame = (frame + 1) % 4;
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    AdaptiveRenderer renderer;
    Rml::SystemInterface system;
    Rml::SetRenderInterface(&renderer);
    Rml::SetSystemInterface(&system);
    if (!Rml::Initialise()) return 1;
    try {
        auto* context = Rml::CreateContext("adaptive-loading", {800,600});
        if (!context) throw std::runtime_error("Loading context creation failed");
        CheckLoading(*context, std::filesystem::absolute(argv[1]).parent_path().generic_string());
        Rml::RemoveContext("adaptive-loading");
        Rml::Shutdown();
        std::cout << "Loading backdrop, progress and animated runner passed\n";
        return 0;
    } catch (const std::exception& error) {
        Rml::Shutdown();
        std::cerr << error.what() << '\n';
        return 1;
    }
}
