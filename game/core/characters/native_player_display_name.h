#pragma once

#include "core/base/game_text_conversion.h"
#include "core/characters/player_manager_object.h"
#include <stdexcept>

namespace pal4 {
// The same owned display-name field consumed by RoleStateWindowPlayerInfo.
// Do not derive a name from a portrait ID or a UI texture resource name.
inline std::string NativePlayerDisplayNameUtf8(const PlayerManagerObjectState& players,
                                              std::uint32_t index) {
    if(index>=players.slots.size())throw std::out_of_range("player display-name index");
    const auto name=players.Word((index*sizeof(PlayerManagerSlotState)+0x9fcu)/4u);
    const auto value=ConvertGameTextToUtf8(name?std::string_view(reinterpret_cast<const char*>(static_cast<std::uintptr_t>(name))):std::string_view{});
    if(!value)throw std::runtime_error("player display-name conversion");
    return *value;
}
}
