#include "ui/rmlui/views/rmlui_i18n.h"
#include <cassert>
#include <iostream>

namespace {
using namespace Rml;
struct NullRenderer final : RenderInterface {
    CompiledGeometryHandle CompileGeometry(Span<const Vertex>, Span<const int>) override { return 1; }
    void RenderGeometry(CompiledGeometryHandle, Vector2f, TextureHandle) override {}
    void ReleaseGeometry(CompiledGeometryHandle) override {}
    TextureHandle LoadTexture(Vector2i&, const String&) override { return 0; }
    TextureHandle GenerateTexture(Span<const Rml::byte>, Vector2i) override { return 0; }
    void ReleaseTexture(TextureHandle) override {}
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rectanglei) override {}
};
}

int main() {
    namespace lang = pal4::portable::i18n;
    using namespace pal4::rmlui::detail;
    NullRenderer renderer;
    Rml::FontEngineInterface fonts;
    Rml::SetRenderInterface(&renderer);
    Rml::SetFontEngineInterface(&fonts);
    if (!Rml::Initialise()) return 1;
    auto* context = Rml::CreateContext("i18n", {800, 600});
    auto* doc = context->LoadDocumentFromMemory(
        R"(<rml><head><title>Languages</title></head><body><div id="legacy">新的开始</div>)"
        R"(<div id="explicit" data-i18n="settings.row.language">界面语言</div>)"
        R"(<div id="dynamic"></div><div id="button" class="content"><span class="system-button-line">储存</span>)"
        R"(<span class="system-button-line">游戏</span></div></body></rml>)");
    assert(doc);
    lang::SetActiveLocale(lang::Locale::ZhCn);
    ApplyDocumentI18n(*doc);
    doc->GetElementById("dynamic")->SetInnerRML("新的开始");
    for (int i = 1; i <= lang::kLocaleCount; ++i) {
        const auto locale = static_cast<lang::Locale>(i % lang::kLocaleCount);
        lang::SetActiveLocale(locale);
        RefreshDocumentI18n(*context);
        assert(doc->GetElementById("legacy")->GetInnerRML() == lang::Tr("rml.main.new_game"));
        assert(doc->GetElementById("explicit")->GetInnerRML() == lang::Tr("settings.row.language"));
        assert(doc->GetElementById("dynamic")->GetInnerRML() == "新的开始");
        auto* button = doc->GetElementById("button");
        if (locale == lang::Locale::ZhCn) assert(button->GetNumChildren() == 2);
        else assert(button->GetInnerRML() == lang::Tr("rml.system.save_game"));
    }
    lang::LoadRuntimeOverlayJson(lang::Locale::ZhCn, R"({"rml.main.new_game":"<b>test</b>"})");
    RefreshDocumentI18n(*context);
    assert(!doc->QuerySelector("b"));
    lang::ClearRuntimeOverlay();
    RefreshDocumentI18n(*context);
    assert(doc->GetElementById("legacy")->GetInnerRML() == "新的开始");
    Rml::Shutdown();
    std::cout << "RmlUi live language cycle passed\n";
}
