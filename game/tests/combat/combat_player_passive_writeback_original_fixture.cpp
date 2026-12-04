#include "core/combat/combat_player_writeback.h"
#include "core/combat/combat_roster.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/original_combat_data.h"
#include "core/characters/player_equipment.h"
#include "core/scene/scene_player_passive_skills.h"
#include "core/combat/native_skill_numeric.h"
#include <algorithm>
#include <bit>
#include <set>
#include <stdexcept>

namespace pal4::portable {
// Controlled slice: learns one actual Stunt whose complete attached chain is
// supported by the Scene Player callbacks, then executes production writeback.
void TestOriginalPassivePlayerWriteback(CombatRoster& combat,PlayerRoster& players,
    PlayerEquipment& inventory,const OriginalCombatData& data,CombatSkillSystemOwner& system) {
    if(combat.Players().size()!=1u)throw std::logic_error("passive writeback fixture needs one Player");
    const auto& entry=combat.Players().front();auto& model=*entry.model;
    if(!CollectScenePlayerPassiveSkills(data,system,model.Equipment(),inventory.Instances(),model.Collections()).empty())
        throw std::logic_error("passive writeback fixture requires no initial passive");
    std::uint32_t chosen_stunt{},chosen_skill{};
    std::array<std::uint32_t,5> expected{};
    for(const auto& [id,record]:data.stunt) {
        const auto* field=record.Find("ATTACHED_SKILL");
        if(!field || !std::holds_alternative<std::uint32_t>(*field))continue;
        const auto skill_id=std::get<std::uint32_t>(*field);auto skill=system.FindSkill(std::bit_cast<std::int32_t>(skill_id));
        if(!skill || system.ReadSkillWord(skill+12u)!=0xffffffffu || system.ReadSkillWord(skill+8u)!=1u ||
           model.HasLearnedStunt(std::bit_cast<std::uint32_t>(id)))continue;
        const auto state=model.ActorState();std::copy_n(state.base.begin()+61,5,expected.begin());
        bool valid=true,wrote=false;std::set<std::uint32_t> seen;
        while(skill) {
            if(!seen.insert(skill).second){valid=false;break;}
            const auto callback=system.FindCallback(std::bit_cast<std::int32_t>(system.ReadSkillWord(skill+16u)));
            if(!callback)break;
            std::int32_t index=-1;
            if(callback==0x580390u)index=4;
            else if(callback==0x580510u)index=0;
            else if(callback==0x580530u)index=1;
            else if(callback==0x5800b0u) {
                const auto kind=TruncateSkillFloat(std::bit_cast<float>(system.ReadSkillWord(skill+24u)));
                if(kind==1)index=2;else if(kind==3)index=3;
            } else if(callback!=0x7e1840u){valid=false;break;}
            if(index>=0){expected[static_cast<std::size_t>(index)]=system.ReadSkillWord(skill+20u);wrote=true;}
            const auto next=system.ReadSkillWord(skill+56u);
            skill=next?system.FindSkill(std::bit_cast<std::int32_t>(next)):0u;
        }
        if(valid && wrote){chosen_stunt=std::bit_cast<std::uint32_t>(id);chosen_skill=skill_id;break;}
    }
    if(!chosen_stunt)throw std::logic_error("no supported original Stunt passive candidate");
    model.InsertLearnedStunt(chosen_stunt);
    SyncCombatPlayers(combat,players,inventory.Instances(),&data,&system);
    const auto& slot=players.Slots().at(entry.source_index);const auto& state=slot.combat_source.State();
    if(std::find(slot.combat_source.Collections().learned.begin(),slot.combat_source.Collections().learned.end(),chosen_stunt)==slot.combat_source.Collections().learned.end() ||
       state.permanent.size()!=1u || state.permanent[0].skill_id!=std::bit_cast<std::int32_t>(chosen_skill) ||
       state.permanent[0].context!=players.ActorIdentity(entry.source_index)+1620u ||
       !std::equal(expected.begin(),expected.end(),state.current.begin()+61))
        throw std::logic_error("original nonempty Stunt passive writeback failed");
}
}
