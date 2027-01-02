#include "adaptive_renderer.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/viewport.h"
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
struct Panel {
    std::string page, name;
    float top, width, height;
};

void CheckPanel(Rml::Context& context, const std::string& assets, const Panel& panel) {
    pal4::rmlui::Session ui(context, assets);
    const auto& page = panel.page;
    ui.Open(page, assets + "/layouts/" + page + ".rml");
    auto& root = ui.Element(page, "Root");
    auto& content = ui.Element(page, panel.name);
    const auto near = [&](float value, float expected) {
        if (std::abs(value - expected) > 1.f)
            throw std::runtime_error(page + " expected " + std::to_string(expected) + " got " + std::to_string(value));
    };
    for (const auto size : {Rml::Vector2i{800,600}, Rml::Vector2i{1600,900}, Rml::Vector2i{1890,810},
                            Rml::Vector2i{576,768}, Rml::Vector2i{3840,2160}, Rml::Vector2i{800,600}}) {
        ui.Resize(size.x, size.y);
        // The original game sets the source rectangle even on wider screens.
        ui.SetRectangle(page, "Root", {0,0,800,600});
        context.Update();
        const pal4::rmlui::UiViewport viewport(size.x, size.y);
        const auto scale = viewport.Scale();
        const auto at = content.GetAbsoluteOffset(Rml::BoxArea::Border);
        const auto box = content.GetBox().GetSize();
        near(root.GetAbsoluteOffset(Rml::BoxArea::Border).x, 0);
        near(root.GetAbsoluteOffset(Rml::BoxArea::Border).y, 0);
        near(root.GetBox().GetSize().x, float(size.x));
        near(root.GetBox().GetSize().y, float(size.y));
        near(at.x + box.x * .5f, size.x * .5f);
        near(at.y, viewport.ToPixels(400, panel.top)[1]);
        near(box.x, panel.width * scale);
        near(box.y, panel.height * scale);
        if (page == "ClickGameWindow") {
            auto* fill = ui.Element(page, "ImgBar").QuerySelector(".frame");
            if (!fill) throw std::runtime_error("Missing energy bar");
            for (float width : {0.f, 133.f, 266.f}) {
                ui.SetRectangle(page, "ImgBar", {0,0,width,20});
                context.Update();
                near(ui.Element(page, "ImgBar").GetBox().GetSize().x, width * scale);
                near(fill->GetBox().GetSize().x, 266 * scale);
            }
        } else if (page != "quickCombat") {
            const bool temperature = page == "TemperatureWindow";
            for (float t : {0.f, .5f, 1.f}) {
                const auto left = temperature ? 33 + t * 235 : 14 + t * 255;
                auto& pointer = ui.Element(page, "ImgPointer");
                pointer.SetProperty("left", std::to_string(left) + "dp");
                context.Update();
                near(pointer.GetAbsoluteOffset(Rml::BoxArea::Border).x - at.x, left * scale);
            }
        }
    }
    const bool click = page == "ClickGameWindow";
    if (!click && page != "quickCombat") return;
    auto& animation = ui.Element(page, click ? "kuaisuanniu" : "tianhe1");
    for (unsigned tick : {0u,1u,2u}) {
        ui.AdvanceTime(tick == 0 ? 0.f : (click ? .11f : .21f));
        context.Update();
        for (unsigned i : {0u,1u}) {
            auto* frame = animation.QuerySelector("[data-sequence-frame=\"" + std::to_string(i) + "\"]");
            if (!frame || frame->IsVisible() != (i == tick % 2) ||
                !frame->GetAttribute<Rml::String>("src", "").starts_with("../skins/hd-"))
                throw std::runtime_error(page + " expected a pair of alternating HD frames");
        }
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
        auto* context = Rml::CreateContext("adaptive-special", {800,600});
        if (!context) throw std::runtime_error("Special window context creation failed");
        const auto assets = std::filesystem::absolute(argv[1]).parent_path().generic_string();
        CheckPanel(*context, assets, {"TemperatureWindow", "ImgDial", 493, 316, 34});
        CheckPanel(*context, assets, {"RepeatGameWindow", "kuaisuanjian", 497, 310, 34});
        CheckPanel(*context, assets, {"ClickGameWindow", "kuaisuanjian", 461, 311, 97});
        CheckPanel(*context, assets, {"quickCombat", "PanelCombat", 172, 232, 140});
        Rml::RemoveContext("adaptive-special");
        Rml::Shutdown();
        std::cout << "Special window geometry, pointers, energy and animations passed\n";
        return 0;
    } catch (const std::exception& error) {
        Rml::Shutdown();
        std::cerr << error.what() << '\n';
        return 1;
    }
}
