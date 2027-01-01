#include "core/session/game_data_role_database.h"
#include "../growth_rules_scope.h"

#include <array>
#include <cstdint>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

struct Runtime final : pal4::IGameDataRoleDatabaseRuntime {
    std::vector<std::string> calls;
    std::map<std::string, std::uint32_t> tables{
        {"Role", 0x1000}, {"CombatPrize", 0x2000},
        {"UpgradeData", 0x3000}, {"Race", 0x4000}};
    std::uint8_t RegisterSchema(std::string_view name,
                                std::uint32_t constructor) override {
        calls.push_back("register:" + std::string(name) + ":" +
                        std::to_string(constructor));
        return 0x5a;
    }
    std::uint32_t FindTable(std::string_view name) override {
        calls.push_back("table:" + std::string(name));
        return tables[std::string(name)];
    }
    std::uint32_t FindProperty(std::string_view name) override {
        calls.push_back("property:" + std::string(name));
        return tables[std::string(name)];
    }
    void ReportMissing(std::string_view name) override {
        calls.push_back("missing:" + std::string(name));
    }
};

void CheckDatabase() {
    const std::array<pal4::GameDataRoleIndexEntry, 4> index{{
        {1001, 3}, {1003, 0}, {1010, 7}, {1011, 2}}};
    using Database = pal4::GameDataRoleDatabase;
    Check(Database::FindRoleRecord(index, 0x5000, 0) == 0x5000 + 960,
          "first key resolves to record index");
    Check(Database::FindRoleRecord(index, 0x5000, 2) == 0x5000,
          "middle key resolves to first record");
    Check(Database::FindRoleRecord(index, 0x5000, 9) == 0x5000 + 2240,
          "last key resolves to record index");
    for (std::int32_t id : {-1, 1, 3, 11})
        Check(Database::FindRoleRecord(index, 0x5000, id) == 0,
              "missing keys return null");
    Check(Database::FindRoleRecord({}, 0x5000, 0) == 0,
          "empty index returns null");

    Runtime runtime;
    Database database;
    Check(database.RegisterSchemas(runtime) == 0x5a &&
              runtime.calls == std::vector<std::string>{
                  "register:Role:5152704",
                  "register:UpgradeData:5155888",
                  "register:CombatPrize:5158512"},
          "schema registration names, callbacks and order");
    runtime.calls.clear();
    Check(database.Load(runtime) == 1 &&
              runtime.calls == std::vector<std::string>{
                  "table:Role", "table:CombatPrize",
                  "table:UpgradeData", "property:Race"} &&
              database.role() == 0x1000 &&
              database.combat_prize() == 0x2000 &&
              database.upgrade_data() == 0x3000 &&
              database.race() == 0x4000,
          "database loads in native order into four slots");
    for (const auto* missing : {"Role", "CombatPrize", "UpgradeData", "Race"}) {
        Runtime failure;
        failure.tables[missing] = 0;
        Database failed;
        bool threw = false;
        try {
            static_cast<void>(failed.Load(failure));
        } catch (const std::runtime_error&) {
            threw = true;
        }
        Check(threw && failure.calls.back() ==
                           "missing:" + std::string(missing),
              "first missing table reports then throws");
        const auto expected_count = std::string_view(missing) == "Role" ? 2u :
            std::string_view(missing) == "CombatPrize" ? 3u :
            std::string_view(missing) == "UpgradeData" ? 4u : 5u;
        Check(failure.calls.size() == expected_count,
              "missing table stops later lookups");
    }
}

void CheckUpgradeSelection() {
    using Selector = pal4::GameDataUpgradeSelector;
    const std::array<pal4::GameDataUpgradeRecordView, 7> records{{
        {0x1000, 8, 20, 40}, {0x10a0, 7, 1, 100},
        {0x1140, 8, 15, 40}, {0x11e0, 8, 12, 41},
        {0x1280, 8, 99, 101}, {0x1320, 8, 100, 1000},
        {0x13c0, 8, 12, 99}}};
    Check(Selector::MatchesRole(records[0], 8) &&
              !Selector::MatchesRole(records[1], 8),
          "role predicate reads record +148");
    Check(Selector::FindNextRecord(records, 8, 40) == 0x11e0,
          "lowest qualifying level wins with first tie retained");
    Check(Selector::FindNextRecord(records, 8, 101) == 0,
          "level 100 excluded and value threshold strict");
    Check(Selector::FindNextRecord(records, 9, 0) == 0,
          "missing role returns null record");
    Check(Selector::PreviousValue(records, 8, 12) == 40,
          "first exact level returns record value minus one");
    Check(Selector::PreviousValue(records, 8, 20) == 39 &&
              Selector::PreviousValue(records, 8, 2) == 0,
          "previous value exact and missing cases");
    Check(Selector::NextValue(records, 8, 13) == 41 &&
              Selector::NextValue(records, 8, 21) == 40 &&
              Selector::NextValue(records, 8, 0) == 0 &&
              Selector::NextValue(records, 8, -1) == 0 &&
              Selector::NextValue(records, 8, 3) == 0,
          "next value uses previous level with nonpositive guard");
    Check(Selector::FindNextRecord({}, 8, 0) == 0 &&
              Selector::PreviousValue({}, 8, 0) == 0 &&
              Selector::NextValue({}, 8, 1) == 0,
          "empty record array");
}

void GrowthOverrides() {
    using namespace growth_test;
    Scope scope([](std::string_view, std::string_view method,
                   std::span<const Input> input, std::span<const Output> out) noexcept {
        if (method=="growthUpper") out[0].value = input[2].value-2;
        else if (method=="growthSelect") {
            // Select a higher level on page one. A bad partial-page index
            // must revert the whole scan to the original first-row winner.
            if (input[3].value == 8) out[0].value=3;
            else if (input[1].value == 0) out[0].value=-1;
            else out[0].value=1;
        } else if (method=="growthStats") {
            out[3].value=111;
            if (input[1].value == 2) out[5].value=0.5;
        } else return false;
        return true;
    });
    using Selector = pal4::GameDataUpgradeSelector;
    std::array<pal4::GameDataUpgradeRecordView,10> rows{};
    rows[0] = {500,1002,1,50};
    for (unsigned i=1;i<rows.size();++i)
        rows[i] = {500u+i,1001,static_cast<int>(i),50};
    Check(Selector::FindNextRecord(rows,1001,0)==504u,
          "selection uses an actual same-role row in source order");
    Check(Selector::FindNextRecord(rows,1001,1)==501u,
          "invalid final page discards earlier accepted pages");
    Check(Selector::PreviousValue(rows,1001,1)==48 &&
          Selector::PreviousValue(rows,1001,2)==49 &&
          Selector::PreviousValue(rows,1001,99)==0, "upper edge and missing row");
    std::array<std::uint32_t,8> stats{10,1,2,3,4,5,6,7};
    const auto before=stats;
    pal4::growth_rules::Stats(1001,2,stats);
    Check(stats==before,"one fractional column rejects the entire row");
    pal4::growth_rules::Stats(1001,3,stats);
    Check(stats[3]==111 && stats[0]==10,"core stat replacement");
}

}  // namespace

int main() {
    try {
        GrowthOverrides();
        CheckDatabase();
        CheckUpgradeSelection();
        std::cout << "game_data_role_database_tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
