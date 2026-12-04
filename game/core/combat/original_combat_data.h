#pragma once
#include "core/resources/original_database.h"
#include <map>
#include <array>
#include <vector>

namespace pal4::portable {
// Values own their strings and never contain x86 addresses. Monster fields
// include original base-structure defaults when omitted by the database.
struct OriginalCombatRecord {
    std::map<std::string,RoleValue,std::less<>> fields;
    [[nodiscard]] const RoleValue* Find(std::string_view name) const noexcept;
};
struct OriginalCombatData {
    std::map<std::int32_t,OriginalCombatRecord> monsters;
    std::map<std::int32_t,OriginalCombatRecord> skills;
    std::map<std::int32_t,OriginalCombatRecord> magic;
    std::map<std::int32_t,OriginalCombatRecord> stunt;
    // Original GameDataEstRegistry layout, not a host address or inferred score.
    std::map<std::int32_t,std::array<std::uint32_t,32>> prizes;
};
[[nodiscard]] OriginalCombatData ReadOriginalCombatData(const OriginalDatabaseCatalogs&);
[[nodiscard]] std::vector<std::int32_t> MonsterPassiveSkills(const OriginalCombatData&, const OriginalCombatRecord&);
}
