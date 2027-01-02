#pragma once
#include "equipment_level.h"
#include "ui/game/control_page_view.h"
#include "ui/game/ui_i18n.h"
#include <array>

namespace pal4::rmlui {
// Trade and SmithWindow display the crafted equipment's EquipType and
// first nonzero role requirement, in original player order (not party order).
enum class RecipeCategory { forge, trade };
inline void AppendRecipeProductCells(portable::ControlListRow& row,
                                     const portable::EquipmentCatalog& catalog,
                                     std::uint32_t product,RecipeCategory page=RecipeCategory::forge) {
    constexpr std::array typeKeys{"rml.equip.sword","rml.equip.dual_swords","rml.equip.qin",
                                  "rml.equip.head_armor","rml.equip.body_armor","rml.equip.foot_armor",
                                  "rml.equip.accessory"};
    std::string category,level;
    if(const auto it=catalog.definitions.find(product);it!=catalog.definitions.end()){
        const auto& equipment=it->second;
        if(equipment.type<typeKeys.size())category=portable::i18n::Tr(page==RecipeCategory::trade && equipment.type<3?"rml.equip.weapon":typeKeys[equipment.type]);
        level=EquipmentLevel(equipment);
    }
    row.cells.push_back({row.key,category});
    row.cells.push_back({row.key,level});
}
}
