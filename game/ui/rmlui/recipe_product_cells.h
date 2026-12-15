#pragma once
#include "core/characters/player_equipment.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <array>
#include <bit>

namespace pal4::rmlui {
// Trade and SmithWindow display the crafted equipment's EquipType and
// first nonzero role requirement, in original player order (not party order).
inline void AppendRecipeProductCells(portable::ControlListRow& row,
                                     const portable::EquipmentCatalog& catalog,
                                     std::uint32_t product) {
    constexpr std::array types{"剑","双剑","琴","头部防具","身体防具","足部防具","佩戴"};
    constexpr std::array limits{"ePT_TIANHE_LV_LMT","ePT_LINSHA_LV_LMT",
                                "ePT_MENGLI_LV_LMT","ePT_ZIYING_LV_LMT"};
    std::string category,level;
    if(const auto it=catalog.definitions.find(product);it!=catalog.definitions.end()){
        const auto& equipment=it->second;
        if(equipment.type<types.size())category=types[equipment.type];
        for(const auto* key:limits){
            const auto field=std::find_if(equipment.fields.begin(),equipment.fields.end(),
                [key](const auto& f){return f.name==key;});
            if(field==equipment.fields.end())continue;
            const auto* value=std::get_if<std::uint32_t>(&field->value);
            if(value && *value){level=std::to_string(std::bit_cast<std::int32_t>(*value));break;}
        }
    }
    row.cells.push_back({row.key,category});
    row.cells.push_back({row.key,level});
}
}
