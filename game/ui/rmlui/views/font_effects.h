#pragma once
#include <RmlUi/Core/FontEffect.h>
#include <RmlUi/Core/FontEffectInstancer.h>
#include <memory>
namespace pal4::rmlui::detail {
// Stops are fractions of each rasterized glyph's height, independent of line
// position or resolution. middle_at=0 preserves the original two-colour effect.
Rml::SharedPtr<Rml::FontEffect> MakeVerticalGradientFontEffect(Rml::Colourb top,Rml::Colourb bottom,
    Rml::Colourb middle={},float middle_at=0,float bottom_at=1);
std::unique_ptr<Rml::FontEffectInstancer> CreateVerticalGradientFontEffectInstancer();
}
