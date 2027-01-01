#include "core/combat/combat_player_source_preparation.h"
#include "core/characters/player.h"
#include "core/objects/game_object_property_access.h"
#include <algorithm>
#include <stdexcept>

namespace pal4::portable {
std::uint32_t CombatPlayerSourcePriority(const PlayerRoster& roster,std::uint32_t index) {
    if(!roster.Prepared() || index>=roster.Slots().size())
        throw std::out_of_range("Combat Player source slot");
    const auto& player=roster.Slots()[index];
    if(!roster.CombatFormation().Includes(index,player.inventory_enabled) || !player.combat_source.Ready())
        throw std::logic_error("Combat Player source is not active");
    const auto& source=player.combat_source.State();
    pal4::GameObjectPropertyState image{};
    std::copy(source.base.begin(),source.base.end(),image.words.begin()+1);
    std::copy(source.current.begin(),source.current.end(),image.words.begin()+85);
    return pal4::GameObjectPropertyAccess::Get167(image);
}
}
