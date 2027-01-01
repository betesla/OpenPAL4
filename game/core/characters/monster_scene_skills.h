#pragma once
#include <bit>
#include "core/characters/monster_behavior_manager.h"
#include "core/scene/arena_skill_state.h"
#include "core/characters/monster_scene_runtime.h"

namespace pal4::portable {
// Both actual scene owners must outlive this service. No independent skill
// list is maintained: every visit reads the active ArenaSkillState records.
class MonsterSceneSkills final : private pal4::IMonsterDistanceTriggerRuntime {
public:
    MonsterSceneSkills(MonsterSceneRuntime&,ArenaSkillState&);
    void Visit(std::uint32_t manager);
    // Run the same distance callback as a placed arena skill. A radial skill
    // creates a one-shot trigger at each eligible creature, never a global stop.
    template<class InRange,class OnHit>
    unsigned immobilize(float seconds,InRange inRange,OnHit onHit){
        if(current_ || !scene_.ActorsBound() || scene_.Failed() || !(seconds>0 && seconds<=60))return 0;
        unsigned count=0;
        for(std::size_t i=0;i<scene_.ActorCount();++i){
            auto& actor=scene_.Actor(i);
            auto& state=actor.State();auto& words=state.words;
            if(!words[0x1f0/4] || !words[0x14/4] || words[0x730/4])continue;
            std::array<float,3> p{};
            for(unsigned n=0;n<3;++n)p[n]=std::bit_cast<float>(words[0xac/4+n]);
            if(!inRange(p))continue;
            pal4::MonsterDistanceTriggerState trigger{1,0,p};
            current_=&actor;
            struct Guard{MonsterSceneActor*& slot;~Guard(){slot=nullptr;}} guard{current_};
            (void)pal4::MonsterDistanceTrigger::Process(trigger,0,state,actor.ManagerToken(),*this);
            if(words[0x730/4]==1){
                words[0x734/4]=std::bit_cast<std::uint32_t>(seconds);
                ++count;onHit(p);
            }
        }
        return count;
    }

private:
    double Distance(const std::array<float,3>&) override;
    void NotifyAt564(std::uint32_t) override;
    std::string AnimationName(std::uint32_t) override;
    bool NameEqualsIgnoreCase(std::string_view,std::string_view) override;
    bool SelectAnimation(std::uint32_t,std::string_view) override;
    MonsterSceneRuntime& scene_;
    ArenaSkillState& skills_;
    MonsterSceneActor* current_{};
};
}
