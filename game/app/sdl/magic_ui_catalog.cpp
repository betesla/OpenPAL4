#include "magic_ui_catalog.h"
#include "core/resources/original_database.h"
#include <algorithm>
#include <bit>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace {
std::size_t Column(const pal4::portable::OriginalTable& table,
                   std::string_view name, unsigned type) {
    const auto it = std::find_if(table.fields.begin(), table.fields.end(),
        [&](const auto& field) { return field.name == name && field.type == type; });
    if (it == table.fields.end())
        throw std::runtime_error("Magic schema mismatch: " + std::string(name));
    return static_cast<std::size_t>(it - table.fields.begin());
}
}

ChapterMagicUiCatalog::ChapterMagicUiCatalog(const pal4::portable::OriginalTable& table) {
    const auto id = Column(table, "ID", 1), category = Column(table, "FELEMENTS", 1);
    const auto kind = Column(table, "AI_CMD_TYPE", 1), name = Column(table, "NAME", 2);
    const auto description = Column(table, "DESCRIPTION", 2), property = Column(table, "PROP", 2);
    const auto threshold = Column(table, "NEED_POINT", 1);
    const auto total = Column(table, "NEED_TOTAL_USED_POINT", 1);
    const auto effect = Column(table, "ATTACHED_SKILL", 1), cost = Column(table, "CONSUMED_MP", 1);
    if (table.rows.size() >= std::numeric_limits<std::uint32_t>::max())
        throw std::length_error("Magic table too large");
    records_.reserve(table.rows.size());
    texts_.reserve(table.rows.size());
    std::unordered_set<std::uint32_t> keys;
    for (const auto& row : table.rows) {
        if (row.size() != table.fields.size()) throw std::runtime_error("incomplete Magic row");
        pal4::MagicDbSkillRecord record;
        record.key = std::get<std::uint32_t>(row.at(id));
        record.category = std::get<std::uint32_t>(row.at(category));
        record.kind = std::get<std::uint32_t>(row.at(kind));
        record.name_address = static_cast<std::uint32_t>(texts_.size() + 1);
        record.threshold_3c = std::get<std::uint32_t>(row.at(threshold));
        record.minimum_total_40 = std::get<std::uint32_t>(row.at(total));
        record.effect_id = std::get<std::uint32_t>(row.at(effect));
        record.cast_cost = std::bit_cast<std::int32_t>(std::get<std::uint32_t>(row.at(cost)));
        if (!keys.insert(record.key).second) throw std::runtime_error("duplicate Magic ID");
        records_.push_back(record);
        texts_.push_back({std::get<std::string>(row.at(name)),
                          std::get<std::string>(row.at(description)),
                          std::get<std::string>(row.at(property))});
    }
}

const std::vector<pal4::MagicDbSkillRecord>& ChapterMagicUiCatalog::Records() const noexcept { return records_; }
const std::string& ChapterMagicUiCatalog::Name(std::uint32_t token) const {
    if (!token) throw std::out_of_range("Magic text token");
    return texts_.at(token - 1).name;
}
const ChapterMagicUiCatalog::Text& ChapterMagicUiCatalog::Find(std::uint32_t key) const {
    const auto it = std::find_if(records_.begin(), records_.end(),
        [key](const auto& record) { return record.key == key; });
    if (it == records_.end()) throw std::out_of_range("Magic record ID");
    return texts_.at(static_cast<std::size_t>(it - records_.begin()));
}
const std::string& ChapterMagicUiCatalog::Description(std::uint32_t key) const { return Find(key).description; }
const std::string& ChapterMagicUiCatalog::Property(std::uint32_t key) const { return Find(key).property; }

ChapterStuntUiCatalog::ChapterStuntUiCatalog(const pal4::portable::OriginalTable& table) {
    const auto id = Column(table, "ID", 1), kind = Column(table, "AI_CMD_TYPE", 1);
    const auto name = Column(table, "NAME", 2), description = Column(table, "DESCRIPTION", 2);
    const auto property = Column(table, "PROP", 2);
    if (table.rows.size() >= std::numeric_limits<std::uint32_t>::max())
        throw std::length_error("Stunt table too large");
    std::unordered_set<std::uint32_t> keys;
    for (const auto& row : table.rows) {
        if (row.size() != table.fields.size()) throw std::runtime_error("incomplete Stunt row");
        pal4::MagicDbStuntRecord record;
        record.key = std::get<std::uint32_t>(row.at(id));
        record.kind = std::get<std::uint32_t>(row.at(kind));
        record.name_address = static_cast<std::uint32_t>(texts_.size() + 1);
        if (!keys.insert(record.key).second) throw std::runtime_error("duplicate Stunt ID");
        records_.push_back(record);
        texts_.push_back({std::get<std::string>(row.at(name)),
                          std::get<std::string>(row.at(description)),
                          std::get<std::string>(row.at(property))});
    }
}
const pal4::MagicDbStuntRecord* ChapterStuntUiCatalog::Find(std::uint32_t key) const noexcept {
    const auto it = std::find_if(records_.begin(), records_.end(),
        [key](const auto& record) { return record.key == key; });
    return it == records_.end() ? nullptr : &*it;
}
std::size_t ChapterStuntUiCatalog::Index(std::uint32_t key) const {
    const auto* record = Find(key);
    if (!record) throw std::out_of_range("Stunt record ID");
    return static_cast<std::size_t>(record - records_.data());
}
const std::string& ChapterStuntUiCatalog::Name(std::uint32_t token) const {
    if (!token) throw std::out_of_range("Stunt text token");
    return texts_.at(token - 1).name;
}
const std::string& ChapterStuntUiCatalog::Description(std::uint32_t key) const { return texts_.at(Index(key)).description; }
const std::string& ChapterStuntUiCatalog::Property(std::uint32_t key) const { return texts_.at(Index(key)).property; }
