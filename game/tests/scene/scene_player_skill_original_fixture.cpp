#include "core/scene/scene_player_skill_execution.h"
#include "core/characters/player.h"
#include "scene_player_skill_outcome_fixture.h"
#include <bit>
#include <stdexcept>

namespace pal4::portable {
// Executes original scalar 7605 and indexed 7400 against the live Scene owner.
// The stage fixture can also call this while a Combat executor remains bound.
void TestOriginalScenePlayerScalar(CombatSkillSystemOwner& system,PlayerRoster& players,std::uint32_t index) {
    ScenePlayerSkillPropertyHost host(players,index);
    const auto before=host.ReadProperties();
    struct Restore {ScenePlayerSkillPropertyHost& host;GameManagerPropertyState state;
        ~Restore(){host.WriteProperties(state);}} restore{host,before};
    TestOriginalSceneOutcome7029(system,host);
    const auto skill=system.FindSkill(7605);
    if(!skill || system.ReadSkillWord(skill+16u)!=9109u)
        throw std::logic_error("original Scene Player Skill7605 callback changed");
    ScenePlayerSkillExecution execution(system,host);
    execution.Process(skill);
    const auto after=host.ReadProperties();
    if(after.words[150u]!=system.ReadSkillWord(skill+20u) ||
       after.words[143u]!=before.words[143u])
        throw std::logic_error("original Scene Player scalar effect was not written to the live actor");
    const auto indexed=system.FindSkill(7400);
    if(!indexed || system.ReadSkillWord(indexed+16u)!=9114u)
        throw std::logic_error("original Scene Player Skill7400 callback changed");
    const auto selector=static_cast<int>(std::bit_cast<float>(system.ReadSkillWord(indexed+20u)));
    if(selector<50 || selector>56)throw std::logic_error("original Skill7400 race selector changed");
    const auto offset=static_cast<std::size_t>(selector-50)+0x25cu/4u;
    const auto initial=std::bit_cast<float>(host.ReadProperties().words[offset]);
    const auto increment=std::bit_cast<float>(system.ReadSkillWord(indexed+24u));
    execution.Process(indexed);
    if(host.ReadProperties().words[offset]!=std::bit_cast<std::uint32_t>(initial+increment))
        throw std::logic_error("original Scene Player indexed effect was not written to the live actor");


}
}
