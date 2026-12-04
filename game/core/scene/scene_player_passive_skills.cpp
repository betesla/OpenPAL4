#include "core/scene/scene_player_passive_skills.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/original_combat_data.h"
#include "core/characters/player_equipment.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace pal4::portable {
std::vector<std::int32_t> CollectScenePlayerPassiveSkills(const OriginalCombatData& data,
    const CombatSkillSystemOwner& skills,const std::array<std::uint32_t,6>& equipment,
    std::span<const EquipmentInstance> inventory,const PlayerCollections& collections) {
    std::vector<std::int32_t> result;
    const auto append=[&](std::uint32_t raw) {
        const auto id=std::bit_cast<std::int32_t>(raw);const auto skill=skills.FindSkill(id);
        if(skill && skills.ReadSkillWord(skill+12u)==0xffffffffu)result.push_back(id);
    };
    for(const auto sequence:equipment) {
        if(!sequence)continue;
        const auto found=std::find_if(inventory.begin(),inventory.end(),[&](const auto& item){return item.sequence==sequence;});
        if(found==inventory.end())continue;
        if(std::count_if(inventory.begin(),inventory.end(),[&](const auto& item){return item.sequence==sequence;})!=1)
            throw std::logic_error("duplicate Scene equipment instance");
        append(found->snapshot.skill);
    }
    const auto collect=[&](const auto& records,std::uint32_t raw) {
        const auto found=records.find(std::bit_cast<std::int32_t>(raw));
        if(found==records.end())return;
        const auto* field=found->second.Find("ATTACHED_SKILL");
        if(!field || !std::holds_alternative<std::uint32_t>(*field))
            throw std::logic_error("Scene passive record has no attached Skill");
        append(std::get<std::uint32_t>(*field));
    };
    for(const auto& list:collections.indexed)for(const auto id:list)collect(data.magic,id);
    for(const auto id:collections.learned)collect(data.stunt,id);
    return result;
}
}
