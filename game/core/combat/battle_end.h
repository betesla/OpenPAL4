#pragma once
#include "core/combat/rewards.h"
#include <functional>
#include <memory>
#include <string_view>
namespace pal4 {class ICombatSystemUiRuntime;class NativeScriptEventRouter;}
namespace pal4::portable {
class ChapterCombatGameStats;class ChapterCombatTimedEvents;
struct ChapterCombatBattleEndInputs {
    ChapterCombatSystemOwner& system;ChapterCombatGameStats& stats;CombatStartOwner& start;
    CombatSkillSystemOwner& skills;CombatSkillExecution& execution;const CombatFormulaCatalog& formulas;
    GameDataEntries& game;Inventory& inventory;PlayerRoster& players;PlayerEquipment& equipment;
    const EquipmentCatalog& equipment_catalog;const OriginalDatabaseCatalogs& database;
    std::span<const UpgradeRecord> upgrades;IChapterCombatRewardGrowth& growth;
    ChapterCombatTimedEvents& timers;pal4::NativeScriptEventRouter& router;pal4::ICombatSystemUiRuntime& ui;
    // Must synchronously execute CombatSystemUi::ShowEnding and consume the
    // borrowed report during its combat_prize event.
    std::function<void(const ChapterCombatReport&)> show_ending;
    std::function<void(std::string_view,std::string_view,float,float,float)> defeat;
    // The owner performs EndSequence after the timer dispatch has returned.
    std::function<void(std::uint32_t)> request_end;
};
class ChapterCombatBattleEnd final {
public:
    explicit ChapterCombatBattleEnd(ChapterCombatBattleEndInputs);
    ~ChapterCombatBattleEnd();
    ChapterCombatBattleEnd(const ChapterCombatBattleEnd&)=delete;
    ChapterCombatBattleEnd& operator=(const ChapterCombatBattleEnd&)=delete;
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
