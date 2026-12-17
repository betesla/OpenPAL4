#pragma once
#include "core/characters/player_equipment.h"
#include <algorithm>
#include <array>
#include <bit>

namespace pal4::rmlui {
inline std::int32_t RequiredLevel(const portable::EquipmentDefinition& item,unsigned role) {
    constexpr std::array limits{"ePT_TIANHE_LV_LMT","ePT_LINSHA_LV_LMT",
                                "ePT_MENGLI_LV_LMT","ePT_ZIYING_LV_LMT"};
    const auto key=limits.at(role);
    const auto it=std::find_if(item.fields.begin(),item.fields.end(),[key](const auto& field){return field.name==key;});
    if(it==item.fields.end())return 0;
    const auto* value=std::get_if<std::uint32_t>(&it->value);
    return value?std::bit_cast<std::int32_t>(*value):0;
}

// The trade and prescription lists use the first permitted role in database order.
inline std::string EquipmentLevel(const portable::EquipmentDefinition& item) {
    for(unsigned role=0;role<4;++role)
        if(const auto level=RequiredLevel(item,role);level>0)return std::to_string(level);
    return {};
}
}
