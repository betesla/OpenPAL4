#include "core/scene/scene_player_skill_collection.h"
#include "core/scene/scene_player_skill_execution.h"
#include "core/characters/player.h"
#include <stdexcept>

namespace pal4::portable {
// The refresh and health hooks are observed here; production must bind the
// actual Player refresh and health owners before using this collection.
void TestOriginalScenePlayerSkillCollection(CombatSkillSystemOwner& system,PlayerRoster& players,std::uint32_t index) {
    ScenePlayerSkillPropertyHost host(players,index);
    const auto before=host.ReadProperties();
    struct Restore {ScenePlayerSkillPropertyHost& host;GameManagerPropertyState state;
        ~Restore(){host.WriteProperties(state);}} restore{host,before};
    const auto& initial=players.Slots().at(index).combat_source.State();
    if(!initial.timed.empty() || !initial.permanent.empty())
        throw std::logic_error("Scene skill collection fixture requires empty contexts");
    ScenePlayerSkillExecution execution(system,host);
    unsigned refresh{},health{};
    ScenePlayerSkillCollection collection(system,execution,host,[&]{++refresh;},[&]{++health;});
    struct Cleanup {ScenePlayerSkillCollection& collection;bool active{true};
        ~Cleanup(){if(active)try{collection.Cleanup();}catch(...){}}} cleanup{collection};
    if(!collection.Apply(7605))throw std::logic_error("original Scene Skill7605 not found");
    const auto& applied=players.Slots().at(index).combat_source.State();
    if(applied.permanent.size()!=1u || applied.permanent[0].skill_id!=7605 ||
       applied.permanent[0].context!=host.ScriptToken() || !refresh || !health)
        throw std::logic_error("original Scene Skill7605 collection insertion failed");
    collection.Process(1u);
    const auto skill=system.FindSkill(7605);
    if(host.ReadProperties().words[150u]!=system.ReadSkillWord(skill+20u))
        throw std::logic_error("original Scene Skill7605 batch effect failed");
    collection.Cleanup();cleanup.active=false;
}
}
