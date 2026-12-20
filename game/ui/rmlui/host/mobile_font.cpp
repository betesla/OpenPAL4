#include "mobile_font.h"
#include <RmlUi/Core.h>
#include "FontEngineInterfaceDefault.h"
#include "FontFaceHandleDefault.h"
#include "FontProvider.h"
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace pal4::rmlui::detail {

void StrengthenGlyph(const Rml::FontGlyph& glyph, int pixel_size) {
    auto* mask = glyph.bitmap_owned_data.get();
    if (!mask || glyph.color_format != Rml::ColorFormat::A8)
        return;
    const auto [width, height] = glyph.bitmap_dimensions;
    // Fractional stroke inside the existing mask. Reverse traversal keeps the
    // two neighbours pristine. Use max, not a sum, to preserve small counters.
    const int weight = std::clamp(pixel_size * 4, 92, 112);
    for (int y = height - 1; y >= 0; --y) {
        for (int x = width - 1; x >= 0; --x) {
            auto* pixel = mask + y * width + x;
            const int alpha = *pixel;
            const int left = x ? pixel[-1] : 0;
            const int above = y ? pixel[-width] : 0;
            const int ink = std::max({alpha, left, (above * 3) / 4});
            *pixel = static_cast<Rml::byte>(alpha + ((255 - alpha) * ink * weight + 32640) / 65280);
        }
    }
}

namespace {
// The default engine owns the glyphs until ReleaseFontResources. Adjust coverage
// before it builds the atlas; shaping, advances, kerning and draw calls are unchanged.
class MobileFontEngine final : public Rml::FontEngineInterfaceDefault {
    std::unordered_map<Rml::FontFaceHandle, std::size_t> counts_;
    std::unordered_set<const Rml::byte*> processed_;

    void Prepare(Rml::FontFaceHandle handle) {
        // This is the same type returned by FontEngineInterfaceDefault::GetFontFaceHandle.
        const auto& face = *reinterpret_cast<const Rml::FontFaceHandleDefault*>(handle);
        const auto& glyphs = face.GetGlyphs();
        auto& count = counts_[handle];
        if (count == glyphs.size())
            return;
        const int size = face.GetFontMetrics().size;
        for (const auto& [ch, glyph] : glyphs) {
            if (!glyph.bitmap_data || glyph.color_format != Rml::ColorFormat::A8 ||
                !processed_.insert(glyph.bitmap_data).second)
                continue;
            if (glyph.bitmap_owned_data) {
                StrengthenGlyph(glyph, size);
                continue;
            }
            // Fallback faces lend their mask through WeakCopy. Only write via
            // its owner and never strengthen a shared bitmap twice.
            for (int i = 0; i < Rml::FontProvider::CountFallbackFontFaces(); ++i) {
                const auto* fallback = Rml::FontProvider::GetFallbackFontFace(i, size);
                if (!fallback || fallback == &face)
                    continue;
                const auto& candidates = fallback->GetGlyphs();
                const auto it = candidates.find(ch);
                if (it != candidates.end() && it->second.bitmap_owned_data.get() == glyph.bitmap_data) {
                    StrengthenGlyph(it->second, size);
                    break;
                }
            }
        }
        count = glyphs.size();
    }

public:
    int GenerateString(Rml::RenderManager& renderer, Rml::FontFaceHandle handle, Rml::FontEffectsHandle effects,
                       Rml::StringView text, Rml::Vector2f position, Rml::ColourbPremultiplied colour,
                       float opacity, const Rml::TextShapingContext& shaping, Rml::TexturedMeshList& meshes) override {
        Prepare(handle);
        return FontEngineInterfaceDefault::GenerateString(renderer, handle, effects, text, position,
                                                          colour, opacity, shaping, meshes);
    }

    void ReleaseFontResources() override {
        counts_.clear();
        processed_.clear();
        FontEngineInterfaceDefault::ReleaseFontResources();
    }
};
}

std::unique_ptr<Rml::FontEngineInterface> CreateMobileFontEngine() {
    return std::make_unique<MobileFontEngine>();
}
}
