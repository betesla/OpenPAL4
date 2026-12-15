#pragma once
#include "core/inventory/inventory.h"
#include "core/resources/numbered_game_record.h"
#include "core/resources/text_catalog.h"
#include "core/characters/role.h"
#include <array>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace pal4::portable {
struct OriginalSceneDefinition {std::uint32_t id{},type{},earthball{};std::string world,scene,title;};
struct OriginalCombatArea {std::uint32_t id{};std::int32_t floor{};std::string world,area;};
struct OriginalQuizQuestion {std::uint32_t id{},right_answer{},category{};std::array<std::string,4> text;};
struct OriginalIntroduction {std::uint32_t id{};std::string name,text;};
struct OriginalHelpTopic {std::uint32_t id{};std::string title;};
struct OriginalHelpTip {
    std::uint32_t id{},topic_id{};
    std::string title,text;
    std::int32_t unlock_progress{};
};
struct OriginalMission {
    std::uint32_t id{};
    std::int32_t required{},category{},availability{};
    float progress{};
    std::string title,picture,description;
};
struct OriginalPicture {std::uint32_t id{};std::string preview,description,file;};
struct OriginalStoryDescription {std::int32_t id{};std::string title,description;};
struct OriginalTable {
    std::vector<RoleField> fields;
    std::vector<std::vector<RoleValue>> rows;
};
struct OriginalDatabaseCatalogs {
    std::vector<pal4::NumberedGameRecord> save_story_records;
    PropertyCatalog properties;
    // Full original order and fields are needed for rank reward selection.
    OriginalTable property_table;
    OriginalTable prescription_table;
    TextCatalog tutorials;
    TextCatalog game_strings;
    std::vector<OriginalSceneDefinition> scenes;
    std::vector<OriginalCombatArea> combat_areas;
    std::vector<OriginalIntroduction> introductions;
    std::vector<OriginalQuizQuestion> quiz_questions;
    // Keep original enumeration/table order: HelpWindow uses it for row indices.
    std::vector<OriginalHelpTopic> help_topics;
    std::vector<OriginalHelpTip> help_tips;
    std::vector<OriginalMission> missions;
    std::vector<OriginalPicture> pictures;
    std::vector<OriginalStoryDescription> story_descriptions;
    // Original shop and goods records, including progress conditions.
    std::unordered_map<std::string,OriginalTable> shop_tables;
    std::unordered_map<std::string,OriginalTable> player_tables;
    std::unordered_map<std::string,OriginalTable> combat_tables;
    std::optional<OriginalTable> combat_formula_config;
};
OriginalDatabaseCatalogs ReadOriginalDatabase(std::span<const std::uint8_t> bytes);
std::unordered_map<std::string,OriginalTable> ReadOriginalShopDatabase(std::span<const std::uint8_t>);
std::unordered_map<std::string,OriginalTable> ReadOriginalShopDatabasePackage(const std::filesystem::path&);
OriginalDatabaseCatalogs ReadOriginalDatabasePackage(const std::filesystem::path& game_data);
std::string ResolveCombatArea(const std::vector<OriginalCombatArea>& areas,
    std::string_view world, std::int32_t current, std::int32_t fallback);
}
