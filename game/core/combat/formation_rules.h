#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <string>

namespace pal4::portable {

// Empty temporary_roles follows the authoritative party. An explicit list
// stages detached combat models in the listed order, never changing the party.
struct CombatFormationRules {
    std::uint32_t limit{3};
    std::vector<std::uint32_t> temporary_roles;
    bool enemy_hud{};
    void Validate() const {
        if (!limit || limit>4 || temporary_roles.size()>limit)
            throw std::invalid_argument("Combat formation requires 1 to 4 positions");
        std::array<bool,4> used{};
        for (auto role:temporary_roles) {
            if(role<1001 || role>1004 || used[role-1001])
                throw std::invalid_argument("temporary_roles: requires distinct original player roles");
            used[role-1001]=true;
        }
    }
    bool Temporary() const noexcept {return !temporary_roles.empty();}
    bool Includes(std::uint32_t index,bool enabled) const {
        if(index>=4)return false;
        return Temporary()?std::find(temporary_roles.begin(),temporary_roles.end(),1001u+index)!=temporary_roles.end():enabled;
    }
};

// The by-value P8 hook contract above is immutable. Extended encounters use
// a distinct type and only project the original seats to legacy validators.
struct CombatLineup:CombatFormationRules {
    // Guests occupy transient stage slots, never persistent DAT slots.
    std::vector<std::string> guests{};

    void Validate() const {
        if (!limit || limit>6 || limit>4+guests.size() || temporary_roles.size()+guests.size()>limit ||
            guests.size()>=limit)
            throw std::invalid_argument("limit: require 1..6 positions, at least one base seat and guest keys for seats above four");
        for(const auto& key:guests){
            const auto sep=key.find(':');
            if(!sep || sep==std::string::npos || sep+1>=key.size() || key.size()>160 ||
               std::count(guests.begin(),guests.end(),key)!=1)
                throw std::invalid_argument("guests: expected unique package:character keys");
        }
        CombatFormationRules{std::min(limit,4u),temporary_roles,enemy_hud}.Validate();
    }
};

// Single chapter interaction thread. A scoped override is not a property of
// a serialized party or an ABI change to PlayerRoster. Snapshot at battle start.
class PlayerRoster;
namespace formation_detail {
struct Selection {
    const PlayerRoster* owner{};
    CombatLineup rules;
};
inline thread_local Selection selection;
} // namespace formation_detail

// Both the cache's entry pose and the motion return point must use this table.
inline constexpr std::array<std::array<float,3>,6> kCombatPlayerFormation{{
    {-58,0,172},{8,0,156},{70,0,170},{6,0,226},{-66,0,234},{78,0,234}
}};
} // namespace pal4::portable
