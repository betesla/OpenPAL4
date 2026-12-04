#include "core/scene/scene_player_passive_skills.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/original_combat_data.h"
#include "core/characters/player_equipment.h"
#include <bit>
#include <stdexcept>

namespace pal4::portable {
void TestOriginalScenePlayerPassiveSkills(const OriginalCombatData& data,CombatSkillSystemOwner& skills) {
    const auto select=[&](const auto& records) {
        for(const auto& [id,record]:records) {
            const auto* attached=record.Find("ATTACHED_SKILL");
            if(!attached || !std::holds_alternative<std::uint32_t>(*attached))continue;
            const auto raw=std::get<std::uint32_t>(*attached);
            const auto skill=skills.FindSkill(std::bit_cast<std::int32_t>(raw));
            if(skill && skills.ReadSkillWord(skill+12u)==0xffffffffu)
                return std::pair{std::bit_cast<std::uint32_t>(id),std::bit_cast<std::int32_t>(raw)};
        }
        throw std::logic_error("original passive Skill source missing");
    };
    const auto magic=select(data.magic),stunt=select(data.stunt);
    if(!skills.FindSkill(7605) || skills.ReadSkillWord(skills.FindSkill(7605)+12u)!=0xffffffffu)
        throw std::logic_error("original equipment passive fixture missing Skill7605");
    EquipmentInstance item;item.sequence=123u;item.snapshot.skill=7605u;
    const std::array inventory{item};const std::array<std::uint32_t,6> equipment{123u,0,0,0,0,0};
    PlayerCollections collections;collections.indexed[1].push_back(magic.first);
    collections.indexed[4].push_back(magic.first);collections.learned.push_back(stunt.first);
    const auto actual=CollectScenePlayerPassiveSkills(data,skills,equipment,inventory,collections);
    if(actual!=std::vector<std::int32_t>{7605,magic.second,magic.second,stunt.second})
        throw std::logic_error("original Scene passive collection order or mapping changed");
}
}
