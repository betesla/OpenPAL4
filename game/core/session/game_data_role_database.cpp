#include "core/session/game_data_role_database.h"
#include "core/characters/growth_rules.h"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace pal4 {

std::uint32_t GameDataRoleDatabase::FindRoleRecord(
    std::span<const GameDataRoleIndexEntry> index,
    std::uint32_t records_begin, std::int32_t id) {
    const auto key = static_cast<std::int32_t>(
        static_cast<std::uint32_t>(id) + 1001u);
    std::size_t first = 0;
    std::size_t count = index.size();
    while (count != 0) {
        const auto half = count / 2;
        if (index[first + half].key >= key) {
            count = half;
        } else {
            first += half + 1;
            count -= half + 1;
        }
    }
    if (first == index.size() || index[first].key != key) return 0;
    return records_begin + 320u * index[first].record_index;
}

std::uint8_t GameDataRoleDatabase::RegisterSchemas(
    IGameDataRoleDatabaseRuntime& runtime) const {
    runtime.RegisterSchema("Role", 0x4e9fc0);
    runtime.RegisterSchema("UpgradeData", 0x4eac30);
    return runtime.RegisterSchema("CombatPrize", 0x4eb670);
}

std::uint8_t GameDataRoleDatabase::Load(
    IGameDataRoleDatabaseRuntime& runtime) {
    const auto require = [&runtime](std::uint32_t value,
                                    std::string_view name) {
        if (value == 0) {
            runtime.ReportMissing(name);
            throw std::runtime_error("missing PAL DB Role table: " +
                                     std::string(name));
        }
    };
    role_ = runtime.FindTable("Role");
    require(role_, "Role");
    combat_prize_ = runtime.FindTable("CombatPrize");
    require(combat_prize_, "CombatPrize");
    upgrade_data_ = runtime.FindTable("UpgradeData");
    require(upgrade_data_, "UpgradeData");
    race_ = runtime.FindProperty("Race");
    require(race_, "Race");
    return 1;
}

bool GameDataUpgradeSelector::MatchesRole(
    const GameDataUpgradeRecordView& record, std::uint32_t role_id) {
    return record.role_id == role_id;
}

namespace {
// Eight records per call: one crossing per page, not per UpgradeData row.
// An invalid page abandons the entire selection; no partial winner survives.
std::uint32_t SelectGrowth(
    std::span<const GameDataUpgradeRecordView> records,
    std::uint32_t role, std::int32_t experience) {
    std::array<GameDataUpgradeRecordView,8> page{};
    std::size_t count = 0;
    std::int32_t best = 100;
    std::uint32_t address = 0;
    std::int32_t native_best = 100;
    std::uint32_t native_address = 0;
    bool accepted = true;
    auto flush = [&]() {
        double index = -1;
        if (!mods::rules::decide(growth_rules::api, "growthSelect",
                {{"role",role},{"experience",experience},{"best",best},{"count",count},
                 {"l0",page[0].level},{"x0",page[0].value},{"l1",page[1].level},{"x1",page[1].value},
                 {"l2",page[2].level},{"x2",page[2].value},{"l3",page[3].level},{"x3",page[3].value},
                 {"l4",page[4].level},{"x4",page[4].value},{"l5",page[5].level},{"x5",page[5].value},
                 {"l6",page[6].level},{"x6",page[6].value},{"l7",page[7].level},{"x7",page[7].value}},
                {{"value",index,-1,static_cast<double>(count-1),true}})) return false;
        if (!std::isfinite(index) || std::trunc(index) != index ||
            index < -1 || index >= static_cast<double>(count)) return false;
        if (index >= 0) {
            const auto& selected = page[static_cast<std::size_t>(index)];
            if (selected.level < 1 || selected.level >= best) return false;
            best = selected.level;
            address = selected.address;
        }
        page = {};
        count = 0;
        return true;
    };
    for (const auto& row : records) {
        if (!GameDataUpgradeSelector::MatchesRole(row, role)) continue;
        if (row.value > experience && row.level < native_best) {
            native_best = row.level;
            native_address = row.address;
        }
        if (!accepted) continue;
        page[count++] = row;
        if (count == page.size()) accepted = flush();
    }
    if (accepted && count) accepted = flush();
    return accepted ? address : native_address;
}
} // namespace

std::uint32_t GameDataUpgradeSelector::FindNextRecord(
    std::span<const GameDataUpgradeRecordView> records,
    std::uint32_t role_id, std::int32_t threshold) {
    if (mods::rules::bound(growth_rules::api)) {
        return SelectGrowth(records, role_id, threshold);
    }
    std::int32_t best_level = 100;
    std::uint32_t best_address = 0;
    for (const auto& record : records) {
        if (MatchesRole(record, role_id) && record.value > threshold &&
            record.level < best_level) {
            best_level = record.level;
            best_address = record.address;
        }
    }
    return best_address;
}

std::int32_t GameDataUpgradeSelector::PreviousValue(
    std::span<const GameDataUpgradeRecordView> records,
    std::uint32_t role_id, std::int32_t level) {
    for (const auto& record : records)
        if (MatchesRole(record, role_id) && record.level == level)
            return growth_rules::Upper(role_id, level,
                static_cast<std::uint32_t>(record.value),
                mods::rules::bound(growth_rules::api) ? NextValue(records,role_id,level) : 0);
    return 0;
}

std::int32_t GameDataUpgradeSelector::NextValue(
    std::span<const GameDataUpgradeRecordView> records,
    std::uint32_t role_id, std::int32_t level) {
    if (level <= 0) return 0;
    for (const auto& record : records)
        if (MatchesRole(record, role_id) && record.level == level - 1)
            return record.value;
    return 0;
}

}  // namespace pal4
