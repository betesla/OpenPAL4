#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <vector>
namespace pal4::portable {
class ChapterCombatSystemOwner;class ChapterCombatGameStats;class CombatStartOwner;class CombatSkillSystemOwner;
struct OriginalDatabaseCatalogs;
struct ChapterCombatRewardItem {std::uint32_t id{},prize_level{};};
// Original Property record order and +152 PRIZE_LEVEL; reject reduced catalogs.
std::vector<ChapterCombatRewardItem> ReadChapterCombatRewardItems(const OriginalDatabaseCatalogs&);

// Host-owned representation of the original 212-byte result and its trees.
struct ChapterCombatReport {
    std::array<std::uint32_t,53> words{};
    std::array<std::map<std::int32_t,std::uint32_t>,2> items;
    std::array<std::vector<std::uint32_t>,4> learned;
    [[nodiscard]] std::uint32_t Word(std::uint32_t offset) const;
    void SetResult(std::uint32_t result);
};

// 571240 over the live System+416 statistics, complete Monster roster and
// the same SkillSystem RNG used by the battle.
ChapterCombatReport PrepareChapterCombatReport(ChapterCombatSystemOwner&,
    ChapterCombatGameStats&,CombatStartOwner&,CombatSkillSystemOwner&);
}
