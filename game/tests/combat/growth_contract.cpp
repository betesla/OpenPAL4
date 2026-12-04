#include "core/combat/growth.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_start_owner.h"
#include "core/resources/original_database.h"
#include <algorithm>
#include <array>
#include <bit>
#include <stdexcept>

namespace pal4::portable {
// Mutates the supplied live Player; invoke at the end of its original-data
// fixture, before actor retirement.
void CheckChapterCombatGrowthContract(ChapterCombatGrowth& growth,CombatStartOwner& start,
    std::uint32_t actor,const OriginalDatabaseCatalogs& db,std::span<const UpgradeRecord> upgrades){
    auto& player=start.Registry().Player(actor);
    const auto next=std::find_if(upgrades.begin(),upgrades.end(),[&](const auto& row){return row.role_id==player.RoleId() && row.level==2u;});
    if(next==upgrades.end())throw std::logic_error("growth contract needs level 2 UpgradeData");
    std::array<std::uint32_t,5> elements{};
    for(unsigned i=0;i<5;++i)elements[i]=player.BasePropertyWord(31u+i);
    (void)player.SetCurrentStat(4u,2);
    growth.UpdatePlayerGrowth(actor);
    for(unsigned i=0;i<8;++i)if(player.BasePropertyWord(1u+i)!=next->stats.core[i])throw std::logic_error("growth base stat mismatch");
    for(unsigned i=0;i<5;++i)if(player.BasePropertyWord(31u+i)!=elements[i])throw std::logic_error("growth base element changed");
    if(player.CurrentStat(7u)!=player.Stat(0u) || player.CurrentStat(9u)!=player.Stat(2u))throw std::logic_error("growth health refill mismatch");
    const auto& table=db.combat_tables.at("Stunt");
    constexpr std::array names{"ePT_TIANHE_LV_LMT","ePT_LINSHA_LV_LMT","ePT_MENGLI_LV_LMT","ePT_ZIYING_LV_LMT"};
    const auto role=player.RoleData().words[4];if(role>=4u)throw std::logic_error("growth role");
    const auto id_column=std::find_if(table.fields.begin(),table.fields.end(),[](const auto& field){return field.name=="ID" && field.type==1u;});
    const auto level_column=std::find_if(table.fields.begin(),table.fields.end(),[&](const auto& field){return field.name==names[role] && field.type==1u;});
    if(id_column==table.fields.end() || level_column==table.fields.end())throw std::logic_error("growth Stunt schema");
    std::vector<std::uint32_t> expected;
    for(const auto& row:table.rows){const auto id=std::get<std::uint32_t>(row.at(id_column-table.fields.begin()));
        const auto level=std::bit_cast<std::int32_t>(std::get<std::uint32_t>(row.at(level_column-table.fields.begin())));
        if(level>0 && level<=2 && !player.HasLearnedStunt(id))expected.push_back(id);}
    if(growth.LearnPlayerStunts(actor)!=expected)throw std::logic_error("growth learned Stunts mismatch");
    if(!growth.LearnPlayerStunts(actor).empty())throw std::logic_error("growth learned duplicate Stunts");
}
}
