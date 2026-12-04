#pragma once
#include "core/combat/report.h"
#include "core/characters/player.h"
#include <cstdint>
#include <span>
#include <vector>
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatStartOwner;class CombatSkillSystemOwner;class CombatSkillExecution;class CombatFormulaCatalog;
class GameDataEntries;class Inventory;class PlayerEquipment;struct EquipmentCatalog;struct OriginalDatabaseCatalogs;

// Must operate on the live ready/control and Player growth owners.
class IChapterCombatRewardGrowth {
public:
    virtual ~IChapterCombatRewardGrowth()=default;
    virtual std::uint32_t FocusActor() const=0;
    virtual void UpdatePlayerGrowth(std::uint32_t actor)=0;
    virtual std::vector<std::uint32_t> LearnPlayerStunts(std::uint32_t actor)=0;
};

ChapterCombatReport ProcessChapterCombatRewards(ChapterCombatReport source,
    ChapterCombatSystemOwner&,CombatStartOwner&,CombatSkillSystemOwner&,CombatSkillExecution&,const CombatFormulaCatalog&,
    GameDataEntries&,Inventory&,PlayerRoster&,PlayerEquipment&,const EquipmentCatalog&,
    const OriginalDatabaseCatalogs&,std::span<const UpgradeRecord>,IChapterCombatRewardGrowth&);
}
