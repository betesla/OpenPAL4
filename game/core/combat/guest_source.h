#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "core/mods/recruit.h"

namespace pal4::portable {
struct EquipmentCatalog;
// Value-only adapter. The chapter may replace this source between encounters;
// no actor stores a Party/VM/Scene pointer. Slot numbers never identify saves.
struct CombatGuest {
    std::string key,name,model;
    std::int32_t hp{},max_hp{},mp{},max_mp{},attack{},defense{},speed{};
    std::uint64_t revision{};
    std::vector<std::string> skills;
};
namespace formation_detail {
inline thread_local const EquipmentCatalog* gear=nullptr;
inline thread_local const mods::Companion* (*profile)(const std::string&)=nullptr;
inline thread_local void (*award)(const std::string&,unsigned,unsigned)=nullptr;
inline const mods::Companion* career(const CombatGuest* guest){
    return profile && guest?profile(guest->key):nullptr;
}
inline thread_local std::vector<CombatGuest> (*snapshot)()=nullptr;
inline thread_local void (*settle)(const std::vector<CombatGuest>&)=nullptr;
}
}
