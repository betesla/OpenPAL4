#pragma once
#include <RmlUi/Core/FontEffect.h>
#include <RmlUi/Core/FontEffectInstancer.h>
#include <memory>
namespace pal4::rmlui::detail {
// Recolour the existing glyph mask without changing its bounds or stroke width.
// Stops are fractions of each rasterized glyph's height, independent of line
// position or resolution. middle_at=0 preserves the original two-colour effect.
Rml::SharedPtr<Rml::FontEffect> MakeVerticalGradientFontEffect(Rml::Colourb top,Rml::Colourb bottom,
    Rml::Colourb middle={},float middle_at=0,float bottom_at=1);
bool ReplacesGlyphFill(const Rml::FontEffect& effect);
std::unique_ptr<Rml::FontEffectInstancer> CreateVerticalGradientFontEffectInstancer();
// relative-outline(width reference-font-size colour [bottom-colour [scale-x]]) resolves
// once per raster size. An opaque or translucent bottom colour enables a ramp.
// For horizontally condensed captions supply the same scale as scaleX().
std::unique_ptr<Rml::FontEffectInstancer> CreateRelativeOutlineInstancer();
Rml::SharedPtr<const Rml::FontEffect> ResolveRelativeOutline(const Rml::FontEffect& effect,int font_pixels);
}
