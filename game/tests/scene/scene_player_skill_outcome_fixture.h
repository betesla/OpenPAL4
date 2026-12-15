#pragma once
#include "core/scene/scene_player_skill_execution.h"
#include "core/base/random_number_generator.h"
#include <bit>
#include <stdexcept>

namespace pal4::portable {
inline void TestOriginalSceneOutcome7029(CombatSkillSystemOwner& system,IScenePlayerSkillPropertyHost& host){
    const auto original=host.ReadProperties();
    struct Restore {IScenePlayerSkillPropertyHost& host;GameManagerPropertyState state;
        ~Restore(){host.WriteProperties(state);}} restore{host,original};
    ScenePlayerSkillExecution execution(system,host);
    const auto outcome=system.FindSkill(7029);
    if(!outcome || system.ReadSkillWord(outcome+16u)!=9100u || system.FindCallback(9100)!=0x57fea0u)
        throw std::logic_error("original Scene Player Skill7029 callback changed");
    auto baseline=host.ReadProperties();constexpr std::size_t fend_off=95u;
    baseline.words[fend_off]=std::bit_cast<std::uint32_t>(0.1f);host.WriteProperties(baseline);
    auto expected_random=system.Random();const auto roll=expected_random.Next();
    const auto threshold=std::bit_cast<float>(system.ReadSkillWord(outcome+20u));
    if(static_cast<double>(roll%1000u)*static_cast<double>(0.001f)>threshold)
        throw std::logic_error("Skill7029 fixture requires a successful first original roll");
    (void)expected_random.Next();const auto token=host.ScriptToken();
    execution.InvokeCallback(0x57fea0u,outcome,token,token,token);
    const auto expected_fend=std::bit_cast<std::uint32_t>(0.1f+0.2f);
    if(host.ReadProperties().words[fend_off]!=expected_fend)
        throw std::logic_error("original Scene Player Skill7029 did not add 0.2 fend-off");
    if(system.Random().Index()!=expected_random.Index())
        throw std::logic_error("original Scene Skill7029 did not consume two random draws");
    for(std::uint32_t i=0;i<pal4::RandomNumberGenerator::kStateCount;++i)
        if(system.Random().StateAt(i)!=expected_random.StateAt(i))
            throw std::logic_error("original Scene Skill7029 changed the shared random stream");
    host.WriteProperties(baseline);execution.Process(outcome);
    if(host.ReadProperties().words[fend_off]!=expected_fend)
        throw std::logic_error("original Scene Skill7029 failed repeat from reset image");
}
}
