#pragma once
#include "core/inventory/portable_forge.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace pal4::portable {
class Inventory;
class PlayerEquipment;
struct OriginalTable;

enum class EnchantStatus { ready, success, unknown_recipe, not_learned,
    insufficient_money, missing_material, invalid_material, invalid_target,
    equipped_target, wrong_category, insufficient_magic, same_skill };
struct EnchantRecipe {
    std::uint32_t id{},skill{};
    std::string name,description,property;
    std::array<std::string,3> effects;
    std::int32_t required_magic{};
    std::array<std::int32_t,7> eligible_categories{};
    std::vector<ForgeMaterial> materials;
};
struct EnchantEvaluation {
    EnchantStatus status{EnchantStatus::unknown_recipe};
    std::uint32_t fee{},current_skill{},new_skill{};
    std::int32_t current_magic{};
    bool replacing{};
};
struct EnchantResult {EnchantStatus status{EnchantStatus::unknown_recipe};};

// Caller handles the original confirmation and success sound. No worn target
// is accepted until its live character/skill owner can be recomputed.
class PortableEnchantment final {
public:
    PortableEnchantment(const OriginalTable&,Inventory&,PlayerEquipment&);
    std::vector<EnchantRecipe> LearnedRecipes() const;
    EnchantEvaluation Evaluate(std::uint32_t recipe,std::uint32_t sequence,ForgeOrigin) const;
    EnchantResult Apply(std::uint32_t recipe,std::uint32_t sequence,ForgeOrigin);
private:
    Inventory& inventory_;
    PlayerEquipment& equipment_;
    std::vector<EnchantRecipe> recipes_;
};
}
