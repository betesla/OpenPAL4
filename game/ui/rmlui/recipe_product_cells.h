#pragma once
#include "equipment_level.h"
#include "ui/game/control_page_view.h"
#include <array>

namespace pal4::rmlui {
// Trade and SmithWindow display the crafted equipment's EquipType and
// first nonzero role requirement, in original player order (not party order).
inline void AppendRecipeProductCells(portable::ControlListRow& row,
                                     const portable::EquipmentCatalog& catalog,
                                     std::uint32_t product) {
    constexpr std::array types{"剑","双剑","琴","头部防具","身体防具","足部防具","佩戴"};
    std::string category,level;
    if(const auto it=catalog.definitions.find(product);it!=catalog.definitions.end()){
        const auto& equipment=it->second;
        if(equipment.type<types.size())category=types[equipment.type];
        level=EquipmentLevel(equipment);
    }
    row.cells.push_back({row.key,category});
    row.cells.push_back({row.key,level});
}
}
