#pragma once
#include <cstdint>
namespace pal4 {
// Semantic source page identities, independent of texture names and geometry.
enum class TradePageFamily : std::uint32_t { Equipment, Property, Prescription };
enum class TradeColumnLayout : std::uint32_t { Equipment, Property, RecipeItem, RecipeMaterial, RecipeSpirit };
// RML declares the same family/category keys. Both source indices fit a byte.
constexpr std::uint32_t TradePageCaptionKey(TradePageFamily family,std::uint32_t category) {
    return (static_cast<std::uint32_t>(family)<<8u)|category;
}
}
